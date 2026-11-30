// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/successors/monitor_program.hpp"

#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/grounder.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/object_view.hpp"
#include "tyr/formalism/planning/binary_constraint_view.hpp"
#include "tyr/formalism/planning/bounded_binary_constraint_view.hpp"
#include "tyr/formalism/planning/bounded_constraint_view.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/interval_binary_constraint_view.hpp"
#include "tyr/formalism/planning/interval_constraint_view.hpp"
#include "tyr/formalism/planning/multi_constraint_view.hpp"
#include "tyr/formalism/planning/preference_constraint_view.hpp"
#include "tyr/formalism/planning/quantified_constraint_view.hpp"
#include "tyr/formalism/planning/state_constraint_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/planning/unary_constraint_view.hpp"
#include "tyr/formalism/predicate_view.hpp"
#include "tyr/formalism/preference_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/storages/monitor_parts.hpp"
#include "tyr/planning/states/storages/temporal_parts.hpp"
#include "tyr/planning/successors/applicability_decl.hpp"
#include "tyr/planning/successors/symbolic.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fmt/format.h>
#include <functional>
#include <initializer_list>
#include <limits>
#include <map>
#include <mutex>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <urd/elements/handle.hpp>
#include <urd/elements/hash.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/slots/slots.hpp>
#include <urd/store.hpp>
#include <utility>
#include <vector>

namespace tyr::planning
{

namespace
{

/// What a node of a progressed formula is: a constant, a state formula (a derived atom, with the value it has where the
/// atom holds), a connective, a future operator of LTLf with a window (next, weak next, until, release), a past one with
/// its memory (yesterday, weak yesterday, since, triggers), or a quantifier not yet expanded. PDDL 3's operators are
/// written in these (compile).
enum class Op : std::uint8_t
{
    TRUE,
    FALSE,
    LEAF,
    AND,
    OR,
    NEXT,
    WEAK_NEXT,
    UNTIL,
    RELEASE,
    YESTERDAY,
    WEAK_YESTERDAY,
    SINCE,
    TRIGGERS,
    FORALL,
    EXISTS,
};

constexpr std::uint32_t true_id = 0;
constexpr std::uint32_t false_id = 1;
/// An argument of a leaf that is an object, not a quantified variable's slot.
constexpr std::uint32_t object_bit = std::uint32_t { 1 } << 31;
/// A window's anchor where it is the position it is first stepped at (a template under a future operator).
constexpr std::uint32_t unanchored = std::numeric_limits<std::uint32_t>::max();
constexpr std::uint32_t no_slot = std::numeric_limits<std::uint32_t>::max();
/// A binding's formula where it is not tracked (its monitor's default applies).
constexpr std::uint32_t untracked = std::numeric_limits<std::uint32_t>::max();
constexpr ygg::float_t infinity = std::numeric_limits<ygg::float_t>::infinity();

/// The times an operator reads, relative to its anchor (a task with durative actions: a timepoint, 0 the origin) or to
/// the position it is next stepped at (a task without: shifted by one per state).
struct Window
{
    ygg::float_t lower = 0;
    ygg::float_t upper = infinity;
    bool lower_strict = false;
    bool upper_strict = false;
    std::uint32_t anchor = 0;

    friend bool operator==(const Window&, const Window&) = default;

    [[nodiscard]] bool untimed() const noexcept { return lower == 0 && !lower_strict && upper == infinity; }
};

/// An entry of a past operator's memory: the formula left of an occurrence (a number for a pure past one: true), stamped
/// with its age in states (no durative actions) or its anchor.
struct Memory
{
    ygg::float_t stamp = 0;
    std::uint32_t formula = true_id;

    friend bool operator==(const Memory&, const Memory&) = default;
};

struct Formula
{
    Op op = Op::TRUE;
    /// LEAF: its atom, its value where the atom holds, and its atom's arguments (slots or objects).
    bool when_atom = true;
    std::uint32_t atom = 0;
    std::vector<std::uint32_t> args;
    std::vector<std::uint32_t> children;
    Window window;
    /// FORALL, EXISTS: the slots of its variables.
    std::uint32_t first_slot = 0;
    std::uint32_t slots = 0;
    std::vector<Memory> memory;

    friend bool operator==(const Formula&, const Formula&) = default;

    /// Empty, its buffers kept.
    void clear()
    {
        op = Op::TRUE;
        when_atom = true;
        atom = 0;
        args.clear();
        children.clear();
        window = Window {};
        first_slot = 0;
        slots = 0;
        memory.clear();
    }
};

struct FormulaHash
{
    std::size_t operator()(const Formula& node) const noexcept
    {
        auto seed = urd::hash_t { 0 };
        urd::hash_combine(seed, static_cast<std::uint8_t>(node.op));
        urd::hash_combine(seed, node.when_atom);
        urd::hash_combine(seed, node.atom);
        urd::hash_combine(seed, urd::hash_range(node.args));
        urd::hash_combine(seed, urd::hash_range(node.children));
        urd::hash_combine(seed, node.window.lower);
        urd::hash_combine(seed, node.window.upper);
        urd::hash_combine(seed, node.window.anchor);
        urd::hash_combine(seed, node.first_slot);
        urd::hash_combine(seed, node.slots);
        for (const auto& memory : node.memory)
        {
            urd::hash_combine(seed, memory.stamp);
            urd::hash_combine(seed, memory.formula);
        }
        return static_cast<std::size_t>(seed);
    }
};

/// A derived atom whose groundings that hold make a binding of a monitor's quantifiers one to step on its own: its
/// predicate and, for each of its terms, the quantifier slot it reads (none: a slot of a quantifier inside).
struct Candidate
{
    std::uint32_t predicate = 0;
    std::vector<std::uint32_t> slots;

    friend bool operator==(const Candidate&, const Candidate&) = default;
};

struct Advanced
{
    std::uint32_t now = true_id;
    std::uint32_t kept = true_id;
};

/// Three-valued truth: whether a binding's formula can no longer hold (false), holds for good (true), or neither.
enum class Truth : std::uint8_t
{
    FALSE,
    UNKNOWN,
    TRUE,
};

struct Valued
{
    std::span<const std::uint32_t> binding;
    Truth value = Truth::UNKNOWN;
};

}

namespace
{
struct Compiled;
}

/// A program's own state (the task's, or a worker's: MonitorProgram::make_worker): the monitors and the pool of formulas
/// it shares with the task's other programs, its builder storage (what it draws its buffers from: ygg's buffer<T>), its
/// caches (a progression's results by formula, valid for the stamp of the binding progressed; a rewrite's likewise: a
/// cache per binding without clearing one of the pool's size), and the lock its callers take (the task's own program is
/// read by whoever has no worker of its own).
struct MonitorProgram::Impl
{
    std::shared_ptr<Compiled> compiled;
    formalism::Builder builders;
    std::vector<Advanced> progressed;
    std::vector<std::uint64_t> progressed_stamps;
    std::uint64_t progression_stamp = 0;
    std::vector<std::uint32_t> rewritten;
    std::vector<std::uint64_t> rewritten_stamps;
    std::uint64_t rewrite_stamp = 0;
    std::mutex lock;
};

namespace
{
using Scratch = MonitorProgram::Impl;
using List = std::vector<std::uint32_t>;
using MemoryList = std::vector<Memory>;
}

namespace
{
struct Compiled
{
    struct Monitor
    {
        /// Its quantifier prefix: whether each slot is universal.
        std::vector<bool> forall;
        std::optional<std::uint32_t> preference;
        /// The slots outside its preference: a violation per binding of them.
        std::uint32_t depth = 0;
        std::uint32_t initial = true_id;
        std::vector<Candidate> candidates;
    };

    bool temporal = false;
    bool precondition_preferences = false;
    std::vector<Monitor> monitors;
    /// The objects a quantifier ranges over: the domain's constants and the task's objects.
    std::vector<std::uint32_t> objects;
    /// A preference's position among the task's, by its name (is-violated reads a name).
    std::map<std::string, std::uint32_t, std::less<>> preference_positions;
    formalism::RepositoryPtr repository;

    mutable std::mutex mutex;
    std::vector<std::unique_ptr<Formula>> nodes;
    std::unordered_map<Formula, std::uint32_t, FormulaHash> ids;

    Compiled()
    {
        auto constant = Formula();
        intern(constant);
        constant.op = Op::FALSE;
        intern(constant);
    }

    /// The id of a formula, interned where it is new (only a new formula is copied).
    std::uint32_t intern(const Formula& node)
    {
        const auto lock = std::lock_guard(mutex);
        if (const auto found = ids.find(node); found != ids.end())
            return found->second;
        const auto id = static_cast<std::uint32_t>(nodes.size());
        nodes.push_back(std::make_unique<Formula>(node));
        ids.emplace(node, id);
        return id;
    }

    // ponytail: one lock for the whole pool, read and written; per-shard locks if many workers step monitors at once.
    [[nodiscard]] const Formula& node(std::uint32_t id) const
    {
        const auto lock = std::lock_guard(mutex);
        return *nodes.at(id);
    }

    [[nodiscard]] std::size_t size() const
    {
        const auto lock = std::lock_guard(mutex);
        return nodes.size();
    }

    /**
     * Simplifying constructors (through the scratch's buffers: building a formula the pool has allocates nothing)
     */

    std::uint32_t make_junction(Scratch& s, Op op, std::span<const std::uint32_t> children)
    {
        const auto identity = op == Op::AND ? true_id : false_id;
        const auto absorbing = op == Op::AND ? false_id : true_id;
        auto flat = s.builders.buffer<List>();
        for (const auto child : children)
        {
            if (child == absorbing)
                return absorbing;
            if (child == identity)
                continue;
            const auto& node = this->node(child);
            if (node.op == op)
                flat->insert(flat->end(), node.children.begin(), node.children.end());
            else
                flat->push_back(child);
        }
        std::ranges::sort(*flat);
        flat->erase(std::unique(flat->begin(), flat->end()), flat->end());
        if (flat->empty())
            return identity;
        if (flat->size() == 1)
            return flat->front();
        auto probe = s.builders.buffer<Formula>();
        probe->op = op;
        probe->children.assign(flat->begin(), flat->end());
        return intern(*probe);
    }

    std::uint32_t make_junction(Scratch& s, Op op, std::initializer_list<std::uint32_t> children)
    { return make_junction(s, op, std::span<const std::uint32_t>(children.begin(), children.size())); }

    std::uint32_t make_and(Scratch& s, std::initializer_list<std::uint32_t> children) { return make_junction(s, Op::AND, children); }

    std::uint32_t make_or(Scratch& s, std::initializer_list<std::uint32_t> children) { return make_junction(s, Op::OR, children); }

    std::uint32_t make_next(Scratch& s, Op op, std::uint32_t child)
    {
        if (op == Op::NEXT && child == false_id)
            return false_id;
        if (op == Op::WEAK_NEXT && child == true_id)
            return true_id;
        auto probe = s.builders.buffer<Formula>();
        probe->op = op;
        probe->children.push_back(child);
        return intern(*probe);
    }

    std::uint32_t make_until(Scratch& s, Op op, Window window, std::uint32_t left, std::uint32_t right)
    {
        // An untimed window reads no anchor.
        if (window.untimed())
            window.anchor = 0;
        // Until needs its right side once: never where it is false; at once where it is true and the window is now on.
        if (op == Op::UNTIL && right == false_id)
            return false_id;
        if (op == Op::RELEASE && right == true_id)
            return true_id;
        if (window.untimed() && op == Op::UNTIL && right == true_id)
            return true_id;
        if (window.untimed() && op == Op::RELEASE && right == false_id)
            return false_id;
        auto probe = s.builders.buffer<Formula>();
        probe->op = op;
        probe->children.push_back(left);
        probe->children.push_back(right);
        probe->window = window;
        return intern(*probe);
    }

    std::uint32_t make_past(Scratch& s, Op op, Window window, std::span<const std::uint32_t> children, std::span<const Memory> memory)
    {
        if (window.untimed())
            window.anchor = 0;
        auto probe = s.builders.buffer<Formula>();
        probe->op = op;
        probe->children.assign(children.begin(), children.end());
        probe->window = window;
        probe->memory.assign(memory.begin(), memory.end());
        return intern(*probe);
    }

    /// The negation, in negation normal form (each operator's dual; a past operator's memory is its dual's: triggers
    /// keeps since's of the negated operands).
    std::uint32_t negate(Scratch& s, std::uint32_t id)
    {
        const auto& node = this->node(id);
        switch (node.op)
        {
            case Op::TRUE:
                return false_id;
            case Op::FALSE:
                return true_id;
            case Op::LEAF:
            {
                auto probe = s.builders.buffer<Formula>();
                *probe = node;
                probe->when_atom = !node.when_atom;
                return intern(*probe);
            }
            case Op::AND:
            case Op::OR:
            {
                auto children = s.builders.buffer<List>();
                for (const auto child : node.children)
                    children->push_back(negate(s, child));
                return make_junction(s, node.op == Op::AND ? Op::OR : Op::AND, *children);
            }
            case Op::NEXT:
            case Op::WEAK_NEXT:
                return make_next(s, node.op == Op::NEXT ? Op::WEAK_NEXT : Op::NEXT, negate(s, node.children[0]));
            case Op::UNTIL:
            case Op::RELEASE:
            {
                const auto left = negate(s, node.children[0]);
                const auto right = negate(s, node.children[1]);
                return make_until(s, node.op == Op::UNTIL ? Op::RELEASE : Op::UNTIL, node.window, left, right);
            }
            case Op::YESTERDAY:
            case Op::WEAK_YESTERDAY:
            {
                auto memory = s.builders.buffer<MemoryList>();
                for (const auto& entry : node.memory)
                    memory->push_back(Memory { entry.stamp, negate(s, entry.formula) });
                const auto child = negate(s, node.children[0]);
                return make_past(s, node.op == Op::YESTERDAY ? Op::WEAK_YESTERDAY : Op::YESTERDAY, node.window, { &child, 1 }, *memory);
            }
            case Op::SINCE:
            case Op::TRIGGERS:
            {
                const auto children = std::array { negate(s, node.children[0]), negate(s, node.children[1]) };
                return make_past(s, node.op == Op::SINCE ? Op::TRIGGERS : Op::SINCE, node.window, children, node.memory);
            }
            case Op::FORALL:
            case Op::EXISTS:
            {
                const auto child = negate(s, node.children[0]);
                auto probe = s.builders.buffer<Formula>();
                *probe = node;
                probe->op = node.op == Op::FORALL ? Op::EXISTS : Op::FORALL;
                probe->children.assign(1, child);
                return intern(*probe);
            }
        }
        throw std::logic_error("MonitorProgram: an unknown operator.");
    }

    /// Starts a rewrite (substitute, renumber): a memo of its own, by formula.
    void begin_rewrite(Scratch& s) const
    {
        ++s.rewrite_stamp;
        const auto count = size();
        if (s.rewritten.size() < count)
        {
            s.rewritten.resize(count);
            s.rewritten_stamps.resize(count, 0);
        }
    }

    /// The formula rewritten by `change(probe)` applied to every node (a copy of it with its children and memory rewritten
    /// already), within a rewrite begun.
    template<typename Change>
    std::uint32_t rewrite(Scratch& s, std::uint32_t id, const Change& change)
    {
        if (id == true_id || id == false_id)
            return id;
        if (id < s.rewritten.size() && s.rewritten_stamps[id] == s.rewrite_stamp)
            return s.rewritten[id];
        const auto& node = this->node(id);
        auto children = s.builders.buffer<List>();
        for (const auto child : node.children)
            children->push_back(rewrite(s, child, change));
        auto memory = s.builders.buffer<MemoryList>();
        for (const auto& entry : node.memory)
            memory->push_back(Memory { entry.stamp, rewrite(s, entry.formula, change) });
        auto result = std::uint32_t {};
        if (node.op == Op::AND || node.op == Op::OR)
        {
            result = make_junction(s, node.op, *children);
        }
        else
        {
            auto probe = s.builders.buffer<Formula>();
            *probe = node;
            probe->children.assign(children->begin(), children->end());
            probe->memory.assign(memory->begin(), memory->end());
            change(*probe);
            result = intern(*probe);
        }
        if (id < s.rewritten.size())
        {
            s.rewritten[id] = result;
            s.rewritten_stamps[id] = s.rewrite_stamp;
        }
        return result;
    }

    /// The formula with the slot `slot` bound to `object`.
    std::uint32_t substitute(Scratch& s, std::uint32_t id, std::uint32_t slot, std::uint32_t object)
    {
        begin_rewrite(s);
        return rewrite(s,
                       id,
                       [&](Formula& node)
                       {
                           for (auto& arg : node.args)
                               if (arg == slot)
                                   arg = object | object_bit;
                       });
    }

    /// Whether a formula has a past operator (a quantifier over it keeps a memory per binding).
    bool has_past(std::uint32_t id)
    {
        const auto& node = this->node(id);
        if (node.op == Op::YESTERDAY || node.op == Op::WEAK_YESTERDAY || node.op == Op::SINCE || node.op == Op::TRIGGERS)
            return true;
        return std::ranges::any_of(node.children, [&](std::uint32_t child) { return has_past(child); });
    }

    /**
     * Compile: a Constraint into core operators.
     */

    /// The window of an interval (lower, upper; [0, infinity] untimed).
    static Window window_of(ygg::float_t lower, ygg::float_t upper, bool nested)
    {
        auto window = Window {};
        window.anchor = nested ? unanchored : 0;
        window.lower = lower;
        window.upper = upper;
        return window;
    }

    /// A state formula: its derived atom, its terms its quantifiers' slots or objects.
    std::uint32_t compile_state(formalism::AtomView<LiftedTag, formalism::DerivedTag> atom)
    {
        auto node = Formula();
        node.op = Op::LEAF;
        node.atom = static_cast<std::uint32_t>(atom.index().value);
        for (const auto term : atom.terms())
            std::visit(
                [&]<typename T>(const T& value)
                {
                    if constexpr (std::same_as<T, formalism::ParameterIndex>)
                        node.args.push_back(static_cast<std::uint32_t>(value.value));
                    else
                        node.args.push_back(static_cast<std::uint32_t>(value.index().value) | object_bit);
                },
                term);
        return intern(node);
    }

    std::uint32_t compile(Scratch& s, formalism::ConstraintView constraint, std::uint32_t slots, bool nested)
    {
        namespace f = formalism;
        const auto operand = [&](f::ConstraintView child) { return compile(s, child, slots, true); };
        const auto timed = [&](ygg::float_t lower, bool lower_strict, ygg::float_t upper, bool upper_strict)
        { return Window { lower, upper, lower_strict, upper_strict, nested ? unanchored : 0 }; };
        const auto untimed = Window { 0, infinity, false, false, nested ? unanchored : 0 };
        const auto inner = Window { 0, infinity, false, false, unanchored };
        // always φ = ⊥ R φ, sometime φ = ⊤ U φ.
        const auto always = [&](std::uint32_t body, Window window) { return make_until(s, Op::RELEASE, window, false_id, body); };
        const auto eventually = [&](std::uint32_t body, Window window) { return make_until(s, Op::UNTIL, window, true_id, body); };
        return std::visit(
            [&]<typename R>(const urd::index_view<R, f::Repository>& node) -> std::uint32_t
            {
                if constexpr (std::same_as<R, f::StateConstraint>)
                {
                    return compile_state(node.atom());
                }
                else if constexpr (std::same_as<R, f::MultiConstraint<f::AndTag>> || std::same_as<R, f::MultiConstraint<f::OrTag>>)
                {
                    auto children = std::vector<std::uint32_t>();
                    for (const auto child : node.operands())
                        children.push_back(compile(s, child, slots, nested));
                    return make_junction(s, std::same_as<R, f::MultiConstraint<f::AndTag>> ? Op::AND : Op::OR, children);
                }
                else if constexpr (std::same_as<R, f::QuantifiedConstraint<f::ForallTag>> || std::same_as<R, f::QuantifiedConstraint<f::ExistsTag>>)
                {
                    const auto count = static_cast<std::uint32_t>(node.variables().size());
                    auto quantified = Formula();
                    quantified.op = std::same_as<R, f::QuantifiedConstraint<f::ForallTag>> ? Op::FORALL : Op::EXISTS;
                    quantified.children.push_back(compile(s, node.operand(), slots + count, nested));
                    quantified.first_slot = slots;
                    quantified.slots = count;
                    return intern(quantified);
                }
                else if constexpr (std::same_as<R, f::PreferenceConstraint>)
                {
                    // A preference inside a formula (not at its top): its formula, its violations not counted apart.
                    return compile(s, node.operand(), slots, nested);
                }
                else if constexpr (std::same_as<R, f::UnaryConstraint<f::NotTag>>)
                {
                    return negate(s, compile(s, node.operand(), slots, nested));
                }
                else if constexpr (std::same_as<R, f::UnaryConstraint<f::AtEndTag>>)
                {
                    // F(φ ∧ last), last = weak next false.
                    return eventually(make_and(s, { operand(node.operand()), make_next(s, Op::WEAK_NEXT, false_id) }), untimed);
                }
                else if constexpr (std::same_as<R, f::UnaryConstraint<f::AlwaysTag>>)
                {
                    return always(operand(node.operand()), untimed);
                }
                else if constexpr (std::same_as<R, f::UnaryConstraint<f::SometimeTag>>)
                {
                    return eventually(operand(node.operand()), untimed);
                }
                else if constexpr (std::same_as<R, f::UnaryConstraint<f::AtMostOnceTag>>)
                {
                    // G(¬φ ∨ (φ W G¬φ)), a W b = b R (a ∨ b).
                    const auto phi = operand(node.operand());
                    const auto never = always(negate(s, phi), inner);
                    const auto weak = make_until(s, Op::RELEASE, inner, never, make_or(s, { phi, never }));
                    return always(make_or(s, { negate(s, phi), weak }), untimed);
                }
                else if constexpr (std::same_as<R, f::UnaryConstraint<f::NextTag>> || std::same_as<R, f::UnaryConstraint<f::WeakNextTag>>)
                {
                    return make_next(s, std::same_as<R, f::UnaryConstraint<f::NextTag>> ? Op::NEXT : Op::WEAK_NEXT, operand(node.operand()));
                }
                else if constexpr (std::same_as<R, f::UnaryConstraint<f::YesterdayTag>> || std::same_as<R, f::UnaryConstraint<f::WeakYesterdayTag>>)
                {
                    const auto yesterday = std::same_as<R, f::UnaryConstraint<f::YesterdayTag>>;
                    const auto child = operand(node.operand());
                    const auto memory = Memory { 0, yesterday ? false_id : true_id };
                    return make_past(s, yesterday ? Op::YESTERDAY : Op::WEAK_YESTERDAY, Window {}, { &child, 1 }, { &memory, 1 });
                }
                else if constexpr (std::same_as<R, f::BinaryConstraint<f::SometimeAfterTag>>)
                {
                    return always(make_or(s, { negate(s, operand(node.left_operand())), eventually(operand(node.right_operand()), inner) }), untimed);
                }
                else if constexpr (std::same_as<R, f::BinaryConstraint<f::SometimeBeforeTag>>)
                {
                    // (ψ ∧ ¬φ) R ¬φ.
                    const auto not_phi = negate(s, operand(node.left_operand()));
                    return make_until(s, Op::RELEASE, untimed, make_and(s, { operand(node.right_operand()), not_phi }), not_phi);
                }
                else if constexpr (std::same_as<R, f::BoundedConstraint<f::WithinTag>>)
                {
                    return eventually(operand(node.operand()), timed(0, false, node.bound(), false));
                }
                else if constexpr (std::same_as<R, f::BoundedConstraint<f::HoldAfterTag>>)
                {
                    return always(operand(node.operand()), timed(node.bound(), true, infinity, false));
                }
                else if constexpr (std::same_as<R, f::BoundedBinaryConstraint<f::AlwaysWithinTag>>)
                {
                    const auto within = Window { 0, node.bound(), false, false, unanchored };
                    return always(make_or(s, { negate(s, operand(node.left_operand())), eventually(operand(node.right_operand()), within) }), untimed);
                }
                else if constexpr (std::same_as<R, f::IntervalConstraint<f::HoldDuringTag>>)
                {
                    return always(operand(node.operand()), timed(node.lower(), false, node.upper(), true));
                }
                else if constexpr (std::same_as<R, f::IntervalConstraint<f::OnceTag>> || std::same_as<R, f::IntervalConstraint<f::HistoricallyTag>>)
                {
                    // once φ = ⊤ S φ, historically φ = ⊥ T φ.
                    const auto once = std::same_as<R, f::IntervalConstraint<f::OnceTag>>;
                    const auto children = std::array { once ? true_id : false_id, operand(node.operand()) };
                    return make_past(s, once ? Op::SINCE : Op::TRIGGERS, window_of(node.lower(), node.upper(), false), children, {});
                }
                else if constexpr (std::same_as<R, f::IntervalBinaryConstraint<f::UntilTag>> || std::same_as<R, f::IntervalBinaryConstraint<f::ReleaseTag>>)
                {
                    const auto left = operand(node.left_operand());
                    const auto right = operand(node.right_operand());
                    const auto op = std::same_as<R, f::IntervalBinaryConstraint<f::UntilTag>> ? Op::UNTIL : Op::RELEASE;
                    return make_until(s, op, window_of(node.lower(), node.upper(), nested), left, right);
                }
                else
                {
                    static_assert(std::same_as<R, f::IntervalBinaryConstraint<f::SinceTag>> || std::same_as<R, f::IntervalBinaryConstraint<f::TriggersTag>>);
                    const auto children = std::array { operand(node.left_operand()), operand(node.right_operand()) };
                    const auto op = std::same_as<R, f::IntervalBinaryConstraint<f::SinceTag>> ? Op::SINCE : Op::TRIGGERS;
                    return make_past(s, op, window_of(node.lower(), node.upper(), false), children, {});
                }
            },
            constraint);
    }

    /// The candidates of a formula: each leaf's atom, its terms read as the prefix's slots.
    void collect_candidates(std::uint32_t id, std::uint32_t prefix, std::vector<Candidate>& out)
    {
        const auto& node = this->node(id);
        if (node.op == Op::LEAF)
        {
            const auto atom = repository->view(urd::index<formalism::Atom<LiftedTag, formalism::DerivedTag>>(node.atom));
            auto candidate = Candidate { static_cast<std::uint32_t>(atom.predicate().index().value), {} };
            for (const auto arg : node.args)
                candidate.slots.push_back((arg & object_bit) == 0 && arg < prefix ? arg : no_slot);
            if (std::ranges::find(out, candidate) == out.end())
                out.push_back(std::move(candidate));
        }
        for (const auto child : node.children)
            collect_candidates(child, prefix, out);
        for (const auto& entry : node.memory)
            collect_candidates(entry.formula, prefix, out);
    }

    /// A top-level formula as monitors: its conjuncts each, its leading quantifiers its prefix.
    void add_monitors(Scratch& s, formalism::ConstraintView constraint, std::vector<bool> forall, std::optional<std::uint32_t> preference, std::uint32_t depth)
    {
        namespace f = formalism;
        const auto all_universal = std::ranges::all_of(forall, [](bool universal) { return universal; });
        if (const auto* conjunction = std::get_if<f::MultiConstraintView<f::AndTag>>(&constraint);
            conjunction != nullptr && !preference.has_value() && all_universal)
        {
            for (const auto operand : conjunction->operands())
                add_monitors(s, operand, forall, preference, depth);
            return;
        }
        if (const auto* universal = std::get_if<f::QuantifiedConstraintView<f::ForallTag>>(&constraint))
        {
            forall.insert(forall.end(), universal->variables().size(), true);
            add_monitors(s, universal->operand(), std::move(forall), preference, depth);
            return;
        }
        if (const auto* existential = std::get_if<f::QuantifiedConstraintView<f::ExistsTag>>(&constraint))
        {
            forall.insert(forall.end(), existential->variables().size(), false);
            add_monitors(s, existential->operand(), std::move(forall), preference, depth);
            return;
        }
        if (const auto* named = std::get_if<f::PreferenceConstraintView>(&constraint); named != nullptr && !preference.has_value())
        {
            const auto depth_here = static_cast<std::uint32_t>(forall.size());
            add_monitors(s, named->operand(), std::move(forall), preference_positions.at(std::string(named->preference().name())), depth_here);
            return;
        }
        auto monitor = Monitor {};
        monitor.forall = std::move(forall);
        monitor.preference = preference;
        monitor.depth = depth;
        monitor.initial = compile(s, constraint, static_cast<std::uint32_t>(monitor.forall.size()), false);
        collect_candidates(monitor.initial, static_cast<std::uint32_t>(monitor.forall.size()), monitor.candidates);
        monitors.push_back(std::move(monitor));
    }

    /**
     * Writing a formula.
     */

    std::string str(std::uint32_t id) const
    {
        const auto& node = this->node(id);
        const auto window = [&]
        {
            if (node.window.untimed() && node.window.anchor == 0)
                return std::string();
            return fmt::format("{}{}, {}{}{} ",
                               node.window.lower_strict ? "(" : "[",
                               node.window.lower,
                               node.window.upper,
                               node.window.upper_strict ? ")" : "]",
                               node.window.anchor == unanchored ? std::string() : fmt::format("#{}", node.window.anchor));
        };
        const auto children = [&](std::string_view name)
        {
            auto out = fmt::format("({} {}", name, window());
            for (const auto child : node.children)
                out += " " + str(child);
            for (const auto& entry : node.memory)
                out += fmt::format(" [{}: {}]", entry.stamp, str(entry.formula));
            return out + ")";
        };
        switch (node.op)
        {
            case Op::TRUE:
                return "true";
            case Op::FALSE:
                return "false";
            case Op::LEAF:
            {
                auto out = std::string(node.when_atom ? "" : "(not ");
                const auto atom = repository->view(urd::index<formalism::Atom<LiftedTag, formalism::DerivedTag>>(node.atom));
                out += fmt::format("({}", atom.predicate().name());
                for (const auto arg : node.args)
                    out += (arg & object_bit) != 0 ? fmt::format(" {}", repository->view(urd::index<formalism::Object>(arg & ~object_bit)).name()) :
                                                     fmt::format(" ?s{}", arg);
                return out + (node.when_atom ? ")" : "))");
            }
            case Op::AND:
                return children("and");
            case Op::OR:
                return children("or");
            case Op::NEXT:
                return children("next");
            case Op::WEAK_NEXT:
                return children("weak-next");
            case Op::UNTIL:
                return children("until");
            case Op::RELEASE:
                return children("release");
            case Op::YESTERDAY:
                return children("yesterday");
            case Op::WEAK_YESTERDAY:
                return children("weak-yesterday");
            case Op::SINCE:
                return children("since");
            case Op::TRIGGERS:
                return children("triggers");
            case Op::FORALL:
                return fmt::format("(forall ?s{}..?s{} {})", node.first_slot, node.first_slot + node.slots - 1, str(node.children[0]));
            case Op::EXISTS:
                return fmt::format("(exists ?s{}..?s{} {})", node.first_slot, node.first_slot + node.slots - 1, str(node.children[0]));
        }
        return "";
    }
};
}  // namespace

namespace
{

using Impl = Compiled;

/// Where the time of the position stepped lies in a window.
enum class Place : std::uint8_t
{
    BELOW,
    INSIDE,
    ABOVE,
};

/// The time of the positions stepped: the step count (windows relative to the position, shifted by one per state) in a
/// task without durative actions; a timepoint of the temporal network otherwise, a condition on it decided by the
/// network, by the case otherwise (its side constrains the network; a check tries every case).
struct Clock
{
    bool temporal = false;
    TemporalNetwork* network = nullptr;
    std::uint32_t now = 0;
    /// The anchors' timepoints (anchor 0: the origin).
    std::vector<std::uint32_t>* anchors = nullptr;
    SymbolicCases* cases = nullptr;
    bool failed = false;

    /// Whether t_j - t_i ≤ bound.
    bool holds(std::uint32_t i, std::uint32_t j, TemporalBound bound)
    {
        if (i == j)
            return bound.value > 0 || (bound.value == 0 && !bound.strict);
        if (!TemporalBound::tighter(bound, network->distance(i, j)))
            return true;
        const auto negation = TemporalBound { -bound.value, !bound.strict };
        if (!TemporalBound::tighter(negation, network->distance(j, i)))
            return false;
        const auto side = cases->decide(i, j, bound.value, bound.strict);
        if (!(side ? network->constrain(i, j, bound) : network->constrain(j, i, negation)))
            failed = true;
        return side;
    }

    /// Whether the network decides that t_j - t_i > bound.
    [[nodiscard]] bool exceeds(std::uint32_t i, std::uint32_t j, TemporalBound bound) const
    { return i != j && !TemporalBound::tighter(TemporalBound { -bound.value, !bound.strict }, network->distance(j, i)); }

    [[nodiscard]] Place place(const Window& window)
    {
        if (window.untimed())
            return Place::INSIDE;
        if (!temporal)
        {
            if (window.lower > 0 || (window.lower == 0 && window.lower_strict))
                return Place::BELOW;
            if (window.upper < 0 || (window.upper == 0 && window.upper_strict))
                return Place::ABOVE;
            return Place::INSIDE;
        }
        const auto anchor = anchors->at(window.anchor);
        // t_now - t_anchor ≥ lower ⇔ t_anchor - t_now ≤ -lower.
        if (!holds(now, anchor, TemporalBound { -window.lower, window.lower_strict }))
            return Place::BELOW;
        if (window.upper != infinity && !holds(anchor, now, TemporalBound { window.upper, window.upper_strict }))
            return Place::ABOVE;
        return Place::INSIDE;
    }

    /// Whether no later position lies in the window (it is past it).
    [[nodiscard]] bool past(const Window& window) const
    {
        if (window.upper == infinity)
            return false;
        if (!temporal)
            return window.upper < 0 || (window.upper == 0 && window.upper_strict);
        return exceeds(anchors->at(window.anchor), now, TemporalBound { window.upper, window.upper_strict });
    }

    /// The anchor of the position stepped (a window spawned here): the origin's, or one at its timepoint.
    [[nodiscard]] std::uint32_t spawn() const
    {
        if (now == 0)
            return 0;
        for (std::uint32_t anchor = 0; anchor < anchors->size(); ++anchor)
            if ((*anchors)[anchor] == now)
                return anchor;
        anchors->push_back(now);
        return static_cast<std::uint32_t>(anchors->size() - 1);
    }

    /// A window's continuation at the next position: shifted by one state without durative actions.
    [[nodiscard]] Window next(Window window) const
    {
        if (temporal || window.untimed())
            return window;
        window.lower -= 1;
        window.upper -= 1;
        if (window.lower < 0)
        {
            window.lower = 0;
            window.lower_strict = false;
        }
        return window;
    }
};

/// The clock of a state's monitors over `network` (its temporal part's, or a check's copy of it): the part's latest
/// happening and anchors (a task without durative actions counts states).
Clock clock_of(const Impl& impl, std::vector<std::uint32_t>& anchors, const TemporalParts* parts, TemporalNetwork* network, SymbolicCases* cases)
{
    anchors.assign(1, 0);
    auto clock = Clock {};
    clock.anchors = &anchors;
    clock.temporal = impl.temporal && parts != nullptr;
    clock.cases = cases;
    if (!clock.temporal)
        return clock;
    clock.network = network;
    for (const auto& role : parts->roles)
    {
        if (role.kind == TemporalRoleKind::LATEST)
            clock.now = role.timepoint;
        else if (role.kind == TemporalRoleKind::ANCHOR)
        {
            if (anchors.size() <= role.variable)
                anchors.resize(role.variable + 1, 0);
            anchors[role.variable] = role.timepoint;
        }
    }
    return clock;
}

/// A leaf's value: in a binding (its atom looked up through `holds`), or where none of its atoms holds (`rest`).
struct LeafValue
{
    bool (*holds)(void* leaves, std::uint32_t atom, std::span<const std::uint32_t> args, std::span<const std::uint32_t> binding) = nullptr;
    void* leaves = nullptr;
    std::span<const std::uint32_t> binding;
    bool rest = false;

    bool operator()(const Formula& leaf) const
    {
        if (rest)
            return !leaf.when_atom;
        return holds(leaves, leaf.atom, leaf.args, binding) ? leaf.when_atom : !leaf.when_atom;
    }
};

/// Progresses formulas through one state, for one binding (its memo the scratch's, stamped for it).
class Progression
{
public:
    Progression(Impl& impl, Scratch& scratch, Clock& clock, LeafValue value) : m_impl(&impl), m_scratch(&scratch), m_clock(&clock), m_value(value)
    {
        ++m_scratch->progression_stamp;
        const auto count = m_impl->size();
        if (m_scratch->progressed.size() < count)
        {
            m_scratch->progressed.resize(count);
            m_scratch->progressed_stamps.resize(count, 0);
        }
    }

    /// The formula left to hold from the next position on (`now`), and the formula with its past operators' memory
    /// through the state (`kept`: what a template under a future operator spawns from).
    Advanced advance(std::uint32_t id)
    {
        if (id == true_id || id == false_id)
            return { id, id };
        auto& s = *m_scratch;
        if (id < s.progressed.size() && s.progressed_stamps[id] == s.progression_stamp)
            return s.progressed[id];
        const auto& node = m_impl->node(id);
        auto result = Advanced {};
        switch (node.op)
        {
            case Op::TRUE:
            case Op::FALSE:
                result = { id, id };
                break;
            case Op::LEAF:
                result = { m_value(node) ? true_id : false_id, id };
                break;
            case Op::AND:
            case Op::OR:
            {
                auto nows = s.builders.buffer<List>();
                auto kepts = s.builders.buffer<List>();
                for (const auto child : node.children)
                {
                    const auto advanced = advance(child);
                    nows->push_back(advanced.now);
                    kepts->push_back(advanced.kept);
                }
                result = { m_impl->make_junction(s, node.op, *nows), m_impl->make_junction(s, node.op, *kepts) };
                break;
            }
            case Op::NEXT:
            case Op::WEAK_NEXT:
            {
                const auto child = advance(node.children[0]);
                result = { child.kept, m_impl->make_next(s, node.op, child.kept) };
                break;
            }
            case Op::UNTIL:
            case Op::RELEASE:
            {
                const auto left = advance(node.children[0]);
                const auto right = advance(node.children[1]);
                auto live = node.window;
                if (m_clock->temporal && !live.untimed() && live.anchor == unanchored)
                    live.anchor = m_clock->spawn();
                const auto place = m_clock->place(live);
                const auto continued = m_clock->next(live);
                const auto ended = place == Place::ABOVE || m_clock->past(continued);
                if (node.op == Op::UNTIL)
                {
                    const auto rest = ended ? false_id : m_impl->make_until(s, Op::UNTIL, continued, left.kept, right.kept);
                    result.now = m_impl->make_or(s, { place == Place::INSIDE ? right.now : false_id, m_impl->make_and(s, { left.now, rest }) });
                }
                else
                {
                    const auto rest = ended ? true_id : m_impl->make_until(s, Op::RELEASE, continued, left.kept, right.kept);
                    result.now = m_impl->make_and(s, { place == Place::INSIDE ? right.now : true_id, m_impl->make_or(s, { left.now, rest }) });
                }
                result.kept = m_impl->make_until(s, node.op, node.window, left.kept, right.kept);
                break;
            }
            case Op::YESTERDAY:
            case Op::WEAK_YESTERDAY:
            {
                const auto child = advance(node.children[0]);
                result.now = advance(node.memory.at(0).formula).now;
                const auto memory = Memory { 0, child.now };
                result.kept = m_impl->make_past(s, node.op, node.window, { &child.kept, 1 }, { &memory, 1 });
                break;
            }
            case Op::SINCE:
            case Op::TRIGGERS:
            {
                const auto left = advance(node.children[0]);
                const auto right = advance(node.children[1]);
                // Triggers keeps the memory of since over its negated operands.
                const auto since = node.op == Op::SINCE;
                const auto left_now = since ? left.now : m_impl->negate(s, left.now);
                const auto right_now = since ? right.now : m_impl->negate(s, right.now);
                auto memory = s.builders.buffer<MemoryList>();
                memory->push_back(Memory { m_clock->temporal ? static_cast<ygg::float_t>(m_clock->spawn()) : 0, right_now });
                for (const auto& entry : node.memory)
                {
                    const auto previous = advance(entry.formula).now;
                    memory->push_back(Memory { m_clock->temporal ? entry.stamp : entry.stamp + 1, m_impl->make_and(s, { left_now, previous }) });
                }
                settle(node.window, *memory);
                auto inside = s.builders.buffer<List>();
                for (const auto& entry : *memory)
                    if (m_clock->place(stamped(node.window, entry.stamp)) == Place::INSIDE)
                        inside->push_back(entry.formula);
                const auto value = m_impl->make_junction(s, Op::OR, *inside);
                result.now = since ? value : m_impl->negate(s, value);
                const auto children = std::array { left.kept, right.kept };
                result.kept = m_impl->make_past(s, node.op, node.window, children, *memory);
                break;
            }
            case Op::FORALL:
            case Op::EXISTS:
            {
                auto nows = s.builders.buffer<List>();
                auto kepts = s.builders.buffer<List>();
                for_each_instance(node,
                                  [&](std::uint32_t instance)
                                  {
                                      const auto advanced = advance(instance);
                                      nows->push_back(advanced.now);
                                      kepts->push_back(advanced.kept);
                                  });
                const auto junction = node.op == Op::FORALL ? Op::AND : Op::OR;
                result.now = m_impl->make_junction(s, junction, *nows);
                result.kept = m_impl->has_past(node.children[0]) ? m_impl->make_junction(s, junction, *kepts) : id;
                break;
            }
        }
        if (id < s.progressed.size())
        {
            s.progressed[id] = result;
            s.progressed_stamps[id] = s.progression_stamp;
        }
        return result;
    }

    /// Whether the formula holds of the trajectory ending at the position stepped.
    bool holds_at_end(std::uint32_t id)
    {
        if (id == true_id)
            return true;
        if (id == false_id)
            return false;
        const auto& node = m_impl->node(id);
        switch (node.op)
        {
            case Op::TRUE:
                return true;
            case Op::FALSE:
                return false;
            case Op::LEAF:
                return m_value(node);
            case Op::AND:
                return std::ranges::all_of(node.children, [&](std::uint32_t child) { return holds_at_end(child); });
            case Op::OR:
                return std::ranges::any_of(node.children, [&](std::uint32_t child) { return holds_at_end(child); });
            case Op::NEXT:
                return false;
            case Op::WEAK_NEXT:
                return true;
            case Op::UNTIL:
            case Op::RELEASE:
            {
                auto live = node.window;
                if (m_clock->temporal && !live.untimed() && live.anchor == unanchored)
                    live.anchor = m_clock->spawn();
                const auto inside = m_clock->place(live) == Place::INSIDE;
                return node.op == Op::UNTIL ? inside && holds_at_end(node.children[1]) : !inside || holds_at_end(node.children[1]);
            }
            case Op::YESTERDAY:
            case Op::WEAK_YESTERDAY:
                return holds_at_end(node.memory.at(0).formula);
            case Op::SINCE:
            case Op::TRIGGERS:
            {
                // Since over the operands (triggers': negated), its memory stepped through the position.
                const auto since = node.op == Op::SINCE;
                const auto left = holds_at_end(node.children[0]) == since;
                const auto right = holds_at_end(node.children[1]) == since;
                auto value =
                    right && m_clock->place(stamped(node.window, m_clock->temporal ? static_cast<ygg::float_t>(m_clock->spawn()) : 0)) == Place::INSIDE;
                for (const auto& entry : node.memory)
                    if (!value && left && holds_at_end(entry.formula)
                        && m_clock->place(stamped(node.window, m_clock->temporal ? entry.stamp : entry.stamp + 1)) == Place::INSIDE)
                        value = true;
                return since ? value : !value;
            }
            case Op::FORALL:
            case Op::EXISTS:
            {
                auto all = true;
                auto any = false;
                for_each_instance(node,
                                  [&](std::uint32_t instance)
                                  {
                                      const auto holds = holds_at_end(instance);
                                      all = all && holds;
                                      any = any || holds;
                                  });
                return node.op == Op::FORALL ? all : any;
            }
        }
        return false;
    }

private:
    /// The window of a past operator's memory entry: relative to its age (no durative actions), or anchored at it.
    [[nodiscard]] Window stamped(Window window, ygg::float_t stamp) const
    {
        if (window.untimed())
            return window;
        if (m_clock->temporal)
        {
            window.anchor = static_cast<std::uint32_t>(stamp);
            return window;
        }
        // An entry of age a is inside where lower ≤ a ≤ upper: as a window relative to now, shifted by -a.
        window.lower -= stamp;
        window.upper -= stamp;
        window.anchor = 0;
        return window;
    }

    /// A past operator's memory, canonical, in place: entries that cannot hold or are past the window dropped, equal
    /// stamps merged; without durative actions and with an unbounded window, entries inside it for good merged at its
    /// lower bound's age (where they stay inside).
    void settle(const Window& window, std::vector<Memory>& memory)
    {
        std::erase_if(memory,
                      [&](const Memory& entry)
                      {
                          if (entry.formula == false_id)
                              return true;
                          if (window.untimed())
                              return false;
                          return m_clock->past(stamped(window, entry.stamp));
                      });
        if (!m_clock->temporal)
        {
            // Ages are whole: inside for good from the lower bound's age on (one past it where it is strict).
            const auto inside_for_good = window.lower_strict ? std::floor(window.lower) + 1 : std::ceil(window.lower);
            for (auto& entry : memory)
            {
                if (window.untimed())
                    entry.stamp = 0;
                else if (window.upper == infinity && entry.stamp > inside_for_good)
                    entry.stamp = inside_for_good;
            }
        }
        std::ranges::sort(memory, [](const Memory& a, const Memory& b) { return a.stamp < b.stamp || (a.stamp == b.stamp && a.formula < b.formula); });
        auto kept = std::size_t { 0 };
        for (std::size_t i = 0; i < memory.size(); ++i)
        {
            if (kept > 0 && memory[kept - 1].stamp == memory[i].stamp)
                memory[kept - 1].formula = m_impl->make_or(*m_scratch, { memory[kept - 1].formula, memory[i].formula });
            else
                memory[kept++] = memory[i];
        }
        memory.resize(kept);
    }

    template<typename Visit>
    void for_each_instance(const Formula& node, Visit visit)
    {
        const auto count = m_impl->objects.size();
        if (count == 0 && node.slots > 0)
            return;
        auto choice = m_scratch->builders.buffer<List>();
        choice->assign(node.slots, 0);
        while (true)
        {
            auto instance = node.children[0];
            for (std::uint32_t k = 0; k < node.slots; ++k)
                instance = m_impl->substitute(*m_scratch, instance, node.first_slot + k, m_impl->objects[(*choice)[k]]);
            visit(instance);
            auto position = std::size_t { 0 };
            while (position < choice->size() && ++(*choice)[position] == count)
                (*choice)[position++] = 0;
            if (position == choice->size())
                return;
        }
    }

    Impl* m_impl;
    Scratch* m_scratch;
    Clock* m_clock;
    LeafValue m_value;
};

Truth truth_of(std::uint32_t formula) { return formula == false_id ? Truth::FALSE : (formula == true_id ? Truth::TRUE : Truth::UNKNOWN); }

/// The value of a quantifier prefix over the bindings `range` (sorted by binding, those below `level` equal) that have a
/// value of their own, every other binding `fallback`: universal slots the least value, existential ones the greatest.
Truth aggregate(const std::vector<bool>& forall, std::span<const Valued> range, std::size_t level, Truth fallback, std::size_t objects)
{
    if (level == forall.size())
        return range.empty() ? fallback : range.front().value;
    const auto universal = forall[level];
    if (objects == 0)
        return universal ? Truth::TRUE : Truth::FALSE;
    auto value = universal ? Truth::TRUE : Truth::FALSE;
    const auto fold = [&](Truth other) { value = universal ? std::min(value, other) : std::max(value, other); };
    auto groups = std::size_t { 0 };
    for (std::size_t first = 0; first < range.size();)
    {
        auto last = first;
        while (last < range.size() && range[last].binding[level] == range[first].binding[level])
            ++last;
        fold(aggregate(forall, range.subspan(first, last - first), level + 1, fallback, objects));
        ++groups;
        first = last;
    }
    if (groups < objects)
        fold(aggregate(forall, {}, level + 1, fallback, objects));
    return value;
}

/// The bindings of the slots below `depth` whose prefix value from `depth` on is false (a preference's violations).
ygg::float_t
count_false(const std::vector<bool>& forall, std::span<const Valued> range, std::size_t level, std::size_t depth, Truth fallback, std::size_t objects)
{
    if (level == depth)
        return aggregate(forall, range, level, fallback, objects) == Truth::FALSE ? 1 : 0;
    auto count = ygg::float_t { 0 };
    auto groups = std::size_t { 0 };
    for (std::size_t first = 0; first < range.size();)
    {
        auto last = first;
        while (last < range.size() && range[last].binding[level] == range[first].binding[level])
            ++last;
        count += count_false(forall, range.subspan(first, last - first), level + 1, depth, fallback, objects);
        ++groups;
        first = last;
    }
    if (groups < objects)
        count += static_cast<ygg::float_t>(objects - groups) * count_false(forall, {}, level + 1, depth, fallback, objects);
    return count;
}

/// The values of the state formulas in a state (closed under the axioms): a leaf's atom grounded in a binding of its
/// monitor's quantifiers and looked up among the state's derived atoms (one not in the repository holds nowhere).
template<TaskKind Kind>
class Leaves
{
public:
    Leaves(const StateContext<Kind>& state, Impl& impl, Scratch& scratch) : m_state(&state), m_impl(&impl), m_scratch(&scratch) {}

    /// Whether the atom `atom` (a lifted derived atom over the slots `args` reads) holds in the binding `binding`.
    bool atom_holds(std::uint32_t atom, std::span<const std::uint32_t> args, std::span<const std::uint32_t> binding)
    {
        auto& s = *m_scratch;
        const auto view = m_impl->repository->view(urd::index<formalism::Atom<LiftedTag, formalism::DerivedTag>>(atom));
        auto positions_held = s.builders.buffer<List>();
        auto& positions = *positions_held;
        auto size = std::uint32_t { 0 };
        for (const auto term : view.terms())
            std::visit(
                [&]<typename T>(const T& value)
                {
                    if constexpr (std::same_as<T, formalism::ParameterIndex>)
                    {
                        positions.push_back(static_cast<std::uint32_t>(value.value));
                        size = std::max(size, static_cast<std::uint32_t>(value.value) + 1);
                    }
                    else
                        positions.push_back(no_slot);
                },
                term);
        auto grounding_held = s.builders.buffer<urd::flat_vector<urd::index<formalism::Object>>>();
        auto& grounding = *grounding_held;
        for (std::uint32_t i = 0; i < size; ++i)
            grounding.push_back(urd::index<formalism::Object>(0));
        for (std::size_t i = 0; i < positions.size(); ++i)
        {
            if (positions[i] == no_slot)
                continue;
            const auto arg = args[i];
            grounding[positions[i]] = urd::index<formalism::Object>((arg & object_bit) != 0 ? arg & ~object_bit : binding[arg]);
        }
        auto context = formalism::GroundingContext<formalism::Builder, formalism::Repository>(s.builders, *m_impl->repository, grounding);
        const auto ground = formalism::try_ground(view, context);
        return ground.has_value() && m_state->atom_storage().test(ground->index());
    }

    /// A leaf's value in a binding.
    LeafValue of(std::span<const std::uint32_t> binding)
    {
        return LeafValue { [](void* leaves, std::uint32_t atom, std::span<const std::uint32_t> args, std::span<const std::uint32_t> values)
                           { return static_cast<Leaves*>(leaves)->atom_holds(atom, args, values); },
                           this,
                           binding,
                           false };
    }

    /// A leaf's value in a binding none of whose leaves' atoms hold.
    static LeafValue rest() { return LeafValue { nullptr, nullptr, {}, true }; }

    /// Appends to `bindings` (untracked: `formulas`) each binding of a monitor's quantifiers some leaf atom of which holds
    /// in the state: the others step as the monitor's default does.
    void candidates(const Impl::Monitor& monitor, List& bindings, List& formulas)
    {
        auto partial = m_scratch->builders.buffer<List>();
        const auto prefix = monitor.forall.size();
        for (const auto index : m_state->atom_storage().atoms())
        {
            const auto atom = m_impl->repository->view(index);
            const auto predicate = static_cast<std::uint32_t>(atom.predicate().index().value);
            for (const auto& candidate : monitor.candidates)
            {
                if (candidate.predicate != predicate)
                    continue;
                const auto objects = atom.row().template get<urd::index<formalism::Object>>();
                partial->assign(prefix, no_slot);
                auto consistent = true;
                for (std::size_t i = 0; i < candidate.slots.size() && consistent; ++i)
                {
                    const auto slot = candidate.slots[i];
                    if (slot == no_slot)
                        continue;
                    const auto object = static_cast<std::uint32_t>(objects[i].value);
                    consistent = (*partial)[slot] == no_slot || (*partial)[slot] == object;
                    (*partial)[slot] = object;
                }
                if (consistent)
                    expand(0, *partial, bindings, formulas);
            }
        }
    }

private:
    /// Every binding the partial one extends (its unset slots over all objects), appended.
    void expand(std::size_t slot, List& partial, List& bindings, List& formulas)
    {
        if (slot == partial.size())
        {
            bindings.insert(bindings.end(), partial.begin(), partial.end());
            formulas.push_back(untracked);
            return;
        }
        if (partial[slot] != no_slot)
        {
            expand(slot + 1, partial, bindings, formulas);
            return;
        }
        for (const auto object : m_impl->objects)
        {
            partial[slot] = object;
            expand(slot + 1, partial, bindings, formulas);
        }
        partial[slot] = no_slot;
    }

    const StateContext<Kind>* m_state;
    Impl* m_impl;
    Scratch* m_scratch;
};

/// The bindings a monitor evaluates on its own in a state (`bindings`, flat: its quantifiers' count of objects each): its tracked bindings (their formulas) and
/// the candidates (their formula the default's), each once, ordered by binding (`order`); the default formula of the
/// others (the initial one where it has none). A monitor without quantifiers has one binding, the empty one.
template<TaskKind Kind>
std::uint32_t
own_bindings(Leaves<Kind>& leaves, const MonitorParts& parts, std::uint32_t index, const Impl::Monitor& monitor, List& bindings, List& formulas, List& order)
{
    bindings.clear();
    formulas.clear();
    order.clear();
    auto fallback = monitor.initial;
    for (const auto& entry : parts.entries)
    {
        if (entry.monitor != index)
            continue;
        if (entry.tracked == 0)
        {
            fallback = entry.formula;
            continue;
        }
        bindings.insert(bindings.end(), parts.objects.begin() + entry.first, parts.objects.begin() + entry.first + entry.count);
        formulas.push_back(entry.formula);
    }
    const auto width = monitor.forall.size();
    if (width == 0)
    {
        formulas.assign(1, fallback);
        order.assign(1, 0);
        return fallback;
    }
    leaves.candidates(monitor, bindings, formulas);
    const auto count = static_cast<std::uint32_t>(formulas.size());
    for (std::uint32_t i = 0; i < count; ++i)
        order.push_back(i);
    const auto binding = [&](std::uint32_t i) { return std::span<const std::uint32_t>(bindings).subspan(static_cast<std::size_t>(i) * width, width); };
    std::ranges::sort(order,
                      [&](std::uint32_t a, std::uint32_t b)
                      {
                          const auto left = binding(a);
                          const auto right = binding(b);
                          if (const auto comparison = std::lexicographical_compare_three_way(left.begin(), left.end(), right.begin(), right.end());
                              comparison != 0)
                              return comparison < 0;
                          // A tracked binding before a candidate of its binding.
                          return formulas[a] != untracked && formulas[b] == untracked;
                      });
    const auto last = std::unique(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) { return std::ranges::equal(binding(a), binding(b)); });
    order.erase(last, order.end());
    return fallback;
}

/// The anchors the formulas of `parts` read renumbered in their order (the origin 0), the formulas rewritten, and the
/// temporal part's anchor roles made the same.
void settle_anchors(Impl& impl, Scratch& s, const List& anchors, MonitorParts& parts, TemporalParts& temporal)
{
    auto anchor_order_held = s.builders.buffer<List>();
    auto& anchor_order = *anchor_order_held;
    anchor_order.assign(1, 0);
    const auto note = [&](std::uint32_t anchor)
    {
        if (anchor != unanchored && std::ranges::find(anchor_order, anchor) == anchor_order.end())
            anchor_order.push_back(anchor);
    };
    const auto collect = [&](const auto& self, std::uint32_t id) -> void
    {
        const auto& node = impl.node(id);
        if ((node.op == Op::UNTIL || node.op == Op::RELEASE) && !node.window.untimed())
            note(node.window.anchor);
        if ((node.op == Op::SINCE || node.op == Op::TRIGGERS) && !node.window.untimed())
            for (const auto& entry : node.memory)
                note(static_cast<std::uint32_t>(entry.stamp));
        for (const auto child : node.children)
            self(self, child);
        for (const auto& entry : node.memory)
            self(self, entry.formula);
    };
    for (const auto& entry : parts.entries)
        collect(collect, entry.formula);
    auto identity = true;
    for (std::uint32_t position = 0; position < anchor_order.size(); ++position)
        identity = identity && anchor_order[position] == position;
    if (!identity)
    {
        const auto renumbered = [&](std::uint32_t anchor)
        { return static_cast<std::uint32_t>(std::ranges::find(anchor_order, anchor) - anchor_order.begin()); };
        impl.begin_rewrite(s);
        for (auto& entry : parts.entries)
            entry.formula = impl.rewrite(s,
                                         entry.formula,
                                         [&](Formula& node)
                                         {
                                             if ((node.op == Op::UNTIL || node.op == Op::RELEASE) && !node.window.untimed() && node.window.anchor != unanchored)
                                                 node.window.anchor = renumbered(node.window.anchor);
                                             if ((node.op == Op::SINCE || node.op == Op::TRIGGERS) && !node.window.untimed())
                                                 for (auto& memory : node.memory)
                                                     memory.stamp = static_cast<ygg::float_t>(renumbered(static_cast<std::uint32_t>(memory.stamp)));
                                         });
    }
    const auto removed = std::ranges::remove_if(temporal.roles, [](const TemporalRole& role) { return role.kind == TemporalRoleKind::ANCHOR; });
    temporal.roles.erase(removed.begin(), removed.end());
    for (std::uint32_t position = 1; position < anchor_order.size(); ++position)
        temporal.roles.push_back(TemporalRole { TemporalRoleKind::ANCHOR, position, anchors.at(anchor_order[position]) });
}

/// Calls `evaluate(clock) -> bool` in each case of the time conditions it reads that the state's temporal network does
/// not decide (each case on a copy of the network, its sides constraining it; a case the network rules out skipped),
/// until it returns true: whether it did. Once, without a network, in a task without durative actions.
template<typename Evaluate>
bool for_each_time_case(const Impl& impl, Scratch& s, const TemporalParts& parts, Evaluate evaluate)
{
    auto anchors = s.builders.buffer<List>();
    if (!impl.temporal)
    {
        auto clock = clock_of(impl, *anchors, nullptr, nullptr, nullptr);
        return evaluate(clock);
    }
    auto network = s.builders.buffer<TemporalNetwork>();
    auto cases = s.builders.buffer<SymbolicCases>();
    auto sides = s.builders.buffer<std::vector<std::uint8_t>>();
    auto pending = s.builders.buffer<std::vector<urd::handle<std::vector<std::uint8_t>>>>();
    while (true)
    {
        cases->begin(*sides);
        *network = parts.network;
        auto clock = clock_of(impl, *anchors, &parts, network.get(), cases.get());
        const auto found = evaluate(clock);
        if (found && !clock.failed)
            return true;
        // The other leaves of the tree of decisions: the case's sides up to a decision past them, that decision holding.
        for (auto last = cases->decided(); last > sides->size(); --last)
        {
            auto child = s.builders.buffer<std::vector<std::uint8_t>>();
            child->assign(sides->begin(), sides->end());
            child->resize(last - 1, 0);
            child->push_back(1);
            pending->push_back(std::move(child));
        }
        if (pending->empty())
            return false;
        sides->assign(pending->back()->begin(), pending->back()->end());
        pending->pop_back();
    }
}

/// The value of each binding of each monitor (its own, and its default's for the others) by `evaluate(progression,
/// formula) -> Truth`, through `clock`; `visit(monitor, values, fallback) -> bool` false stops: whether none did.
template<TaskKind Kind, typename Evaluate, typename Visit>
bool for_each_monitor(const StateContext<Kind>& state, Impl& impl, Scratch& s, Clock& clock, Evaluate evaluate, Visit visit)
{
    auto leaves = Leaves<Kind>(state, impl, s);
    auto bindings = s.builders.buffer<List>();
    auto formulas = s.builders.buffer<List>();
    auto order = s.builders.buffer<List>();
    auto values = s.builders.buffer<std::vector<Valued>>();
    const auto& parts = state.monitor_storage().parts();
    for (std::uint32_t index = 0; index < impl.monitors.size(); ++index)
    {
        const auto& monitor = impl.monitors[index];
        const auto fallback = own_bindings(leaves, parts, index, monitor, *bindings, *formulas, *order);
        const auto width = monitor.forall.size();
        values->clear();
        for (const auto i : *order)
        {
            const auto binding = std::span<const std::uint32_t>(*bindings).subspan(static_cast<std::size_t>(i) * width, width);
            auto progression = Progression(impl, s, clock, leaves.of(binding));
            values->push_back(Valued { binding, evaluate(progression, (*formulas)[i] == untracked ? fallback : (*formulas)[i]) });
        }
        auto value = Truth::UNKNOWN;
        if (width > 0)
        {
            auto rest = Progression(impl, s, clock, Leaves<Kind>::rest());
            value = evaluate(rest, fallback);
        }
        if (!visit(monitor, std::span<const Valued>(*values), value))
            return false;
    }
    return true;
}

Truth ends_holding(Progression& progression, std::uint32_t formula) { return progression.holds_at_end(formula) ? Truth::TRUE : Truth::FALSE; }

}

template<TaskKind Kind>
MonitorProgram::MonitorProgram(const Task<Kind>& task) : m_impl(std::make_unique<Impl>())
{
    m_impl->compiled = std::make_shared<Compiled>();
    auto& impl = *m_impl->compiled;
    impl.repository = task.repository();
    const auto view = task.task();
    const auto domain = view.domain();
    impl.temporal =
        !view.timed_literals().empty() || std::ranges::any_of(domain.actions(), [](const auto action) { return action.temporal_part().has_value(); });
    impl.precondition_preferences =
        std::ranges::any_of(domain.actions(), [](const auto action) { return !action.preferences().empty() || !action.end_preferences().empty(); });
    for (const auto constant : domain.constants())
        impl.objects.push_back(static_cast<std::uint32_t>(constant.index().value));
    for (const auto object : view.objects())
        impl.objects.push_back(static_cast<std::uint32_t>(object.index().value));
    auto position = std::uint32_t { 0 };
    for (const auto preference : view.preferences())
        impl.preference_positions.emplace(std::string(preference.name()), position++);
    for (const auto constraint : domain.constraints())
        impl.add_monitors(*m_impl, constraint, {}, std::nullopt, 0);
    for (const auto constraint : view.constraints())
        impl.add_monitors(*m_impl, constraint, {}, std::nullopt, 0);
}

MonitorProgram::MonitorProgram(std::unique_ptr<Impl> impl) : m_impl(std::move(impl)) {}

MonitorProgram::~MonitorProgram() = default;

std::unique_ptr<MonitorProgram> MonitorProgram::make_worker() const
{
    auto impl = std::make_unique<Impl>();
    impl->compiled = m_impl->compiled;
    return std::unique_ptr<MonitorProgram>(new MonitorProgram(std::move(impl)));
}

formalism::Builder& MonitorProgram::builders() const noexcept { return m_impl->builders; }

bool MonitorProgram::empty() const noexcept { return m_impl->compiled->monitors.empty() && !m_impl->compiled->precondition_preferences; }

bool MonitorProgram::has_monitors() const noexcept { return !m_impl->compiled->monitors.empty(); }

bool MonitorProgram::temporal() const noexcept { return m_impl->compiled->temporal; }

std::size_t MonitorProgram::size() const noexcept { return m_impl->compiled->monitors.size(); }

std::uint32_t MonitorProgram::initial(std::size_t monitor) const { return m_impl->compiled->monitors.at(monitor).initial; }

std::optional<std::uint32_t> MonitorProgram::preference(std::size_t monitor) const { return m_impl->compiled->monitors.at(monitor).preference; }

std::string MonitorProgram::formula(std::uint32_t formula) const { return m_impl->compiled->str(formula); }

template<TaskKind Kind>
bool step_monitors(const StateContext<Kind>& parent, MonitorParts& successor, const MonitorProgram& program, MonitorTime time)
{
    auto& s = program.impl();
    auto& impl = *s.compiled;
    if (impl.monitors.empty())
        return true;
    const auto lock = std::lock_guard(s.lock);
    auto anchors = s.builders.buffer<List>();
    auto bindings = s.builders.buffer<List>();
    auto formulas = s.builders.buffer<List>();
    auto order = s.builders.buffer<List>();
    auto values = s.builders.buffer<std::vector<Valued>>();
    const auto& parent_parts = parent.monitor_storage().parts();
    auto clock = clock_of(impl, *anchors, time.parts, time.parts != nullptr ? &time.parts->network : nullptr, time.cases);
    auto leaves = Leaves<Kind>(parent, impl, s);
    successor.entries.clear();
    successor.objects.clear();
    auto dead = false;
    for (std::uint32_t index = 0; index < impl.monitors.size(); ++index)
    {
        const auto& monitor = impl.monitors[index];
        const auto fallback = own_bindings(leaves, parent_parts, index, monitor, *bindings, *formulas, *order);
        const auto width = monitor.forall.size();
        if (width == 0)
        {
            auto progression = Progression(impl, s, clock, leaves.of({}));
            const auto next = progression.advance(fallback).now;
            if (next != monitor.initial)
                successor.entries.push_back(MonitorEntry { index, 0, next, 0, 0 });
            dead = dead || (!monitor.preference.has_value() && next == false_id);
            continue;
        }
        auto rest = Progression(impl, s, clock, Leaves<Kind>::rest());
        const auto next_fallback = rest.advance(fallback).now;
        if (next_fallback != monitor.initial)
            successor.entries.push_back(MonitorEntry { index, 0, next_fallback, 0, 0 });
        values->clear();
        for (const auto i : *order)
        {
            const auto binding = std::span<const std::uint32_t>(*bindings).subspan(static_cast<std::size_t>(i) * width, width);
            auto progression = Progression(impl, s, clock, leaves.of(binding));
            const auto next = progression.advance((*formulas)[i] == untracked ? fallback : (*formulas)[i]).now;
            if (next == next_fallback)
                continue;
            successor.entries.push_back(
                MonitorEntry { index, 1, next, static_cast<std::uint32_t>(successor.objects.size()), static_cast<std::uint32_t>(width) });
            for (const auto object : binding)
                successor.objects.push_back(object);
            values->push_back(Valued { binding, truth_of(next) });
        }
        if (!monitor.preference.has_value())
            dead = dead || aggregate(monitor.forall, *values, 0, truth_of(next_fallback), impl.objects.size()) == Truth::FALSE;
    }
    if (clock.temporal)
        settle_anchors(impl, s, *anchors, successor, *time.parts);
    return !dead && !clock.failed;
}

template<TaskKind Kind>
void count_preference_violations(const StateContext<Kind>& state,
                                 formalism::ConstraintListView preferences,
                                 std::span<const std::uint32_t> objects,
                                 MonitorParts& successor,
                                 const MonitorProgram& program)
{
    if (preferences.empty())
        return;
    auto& s = program.impl();
    auto& impl = *s.compiled;
    const auto lock = std::lock_guard(s.lock);
    auto leaves = Leaves<Kind>(state, impl, s);
    for (const auto preference : preferences)
    {
        // (forall (vars) (preference name state)), or (preference name state); a state formula possibly negated.
        auto node = preference;
        auto quantified = std::uint32_t { 0 };
        while (const auto* universal = std::get_if<formalism::QuantifiedConstraintView<formalism::ForallTag>>(&node))
        {
            quantified += static_cast<std::uint32_t>(universal->variables().size());
            node = universal->operand();
        }
        const auto* named = std::get_if<formalism::PreferenceConstraintView>(&node);
        if (named == nullptr)
            throw std::logic_error("MonitorProgram: a precondition preference is a named state formula.");
        auto leaf = named->operand();
        auto negated = false;
        if (const auto* negation = std::get_if<formalism::UnaryConstraintView<formalism::NotTag>>(&leaf))
        {
            negated = true;
            leaf = negation->operand();
        }
        const auto* state_formula = std::get_if<formalism::StateConstraintView>(&leaf);
        if (state_formula == nullptr)
            throw std::logic_error("MonitorProgram: a precondition preference is a named state formula.");
        const auto position = impl.preference_positions.find(std::string_view(named->preference().name()))->second;
        const auto atom = state_formula->atom();
        auto args = s.builders.buffer<List>();
        for (const auto term : atom.terms())
            std::visit(
                [&]<typename T>(const T& value)
                {
                    if constexpr (std::same_as<T, formalism::ParameterIndex>)
                        args->push_back(static_cast<std::uint32_t>(value.value));
                    else
                        args->push_back(static_cast<std::uint32_t>(value.index().value) | object_bit);
                },
                term);
        auto violations = ygg::float_t { 0 };
        if (quantified == 0)
        {
            const auto holds = leaves.atom_holds(static_cast<std::uint32_t>(atom.index().value), *args, objects);
            violations = holds == negated ? 1 : 0;
        }
        else
        {
            // The bindings of its variables where its atom holds: the ground atoms of its predicate that agree with the
            // action's objects, each covering every object for the variables it does not read.
            const auto arity = static_cast<std::uint32_t>(objects.size());
            auto read = s.builders.buffer<List>();
            read->assign(quantified, 0);
            for (const auto arg : *args)
                if ((arg & object_bit) == 0 && arg >= arity)
                    (*read)[arg - arity] = 1;
            auto bindings_held = s.builders.buffer<List>();
            auto& bindings = *bindings_held;
            const auto predicate = atom.predicate().index();
            auto binding = s.builders.buffer<List>();
            for (const auto index : state.atom_storage().atoms())
            {
                const auto ground = impl.repository->view(index);
                if (ground.predicate().index() != predicate)
                    continue;
                const auto values = ground.row().template get<urd::index<formalism::Object>>();
                binding->assign(quantified, no_slot);
                auto agrees = true;
                for (std::size_t i = 0; i < args->size() && agrees; ++i)
                {
                    const auto object = static_cast<std::uint32_t>(values[i].value);
                    const auto arg = (*args)[i];
                    if ((arg & object_bit) != 0)
                        agrees = (arg & ~object_bit) == object;
                    else if (arg < arity)
                        agrees = objects[arg] == object;
                    else
                    {
                        agrees = (*binding)[arg - arity] == no_slot || (*binding)[arg - arity] == object;
                        (*binding)[arg - arity] = object;
                    }
                }
                if (agrees)
                    bindings.insert(bindings.end(), binding->begin(), binding->end());
            }
            // The distinct bindings covered.
            const auto count = static_cast<std::uint32_t>(bindings.size() / quantified);
            auto order_held = s.builders.buffer<List>();
            auto& order = *order_held;
            for (std::uint32_t i = 0; i < count; ++i)
                order.push_back(i);
            const auto at = [&](std::uint32_t i)
            { return std::span<const std::uint32_t>(bindings).subspan(static_cast<std::size_t>(i) * quantified, quantified); };
            std::ranges::sort(order, [&](std::uint32_t a, std::uint32_t b) { return std::ranges::lexicographical_compare(at(a), at(b)); });
            const auto last = std::unique(order.begin(), order.end(), [&](std::uint32_t a, std::uint32_t b) { return std::ranges::equal(at(a), at(b)); });
            const auto covered = static_cast<ygg::float_t>(last - order.begin());
            const auto objects_count = static_cast<ygg::float_t>(impl.objects.size());
            auto unread = ygg::float_t { 1 };
            for (const auto variable : *read)
                if (variable == 0)
                    unread *= objects_count;
            const auto holding = covered * unread;
            const auto total = std::pow(objects_count, static_cast<ygg::float_t>(quantified));
            violations = negated ? holding : total - holding;
        }
        if (violations == 0)
            continue;
        auto& counts = successor.counts;
        const auto found = std::ranges::find_if(counts, [&](const PreferenceCount& count) { return count.preference == position; });
        if (found != counts.end())
            found->count += static_cast<std::uint32_t>(violations);
        else
        {
            counts.push_back(PreferenceCount { position, static_cast<std::uint32_t>(violations) });
            std::ranges::sort(counts, {}, &PreferenceCount::preference);
        }
    }
}

template<TaskKind Kind>
bool monitors_viable(const StateContext<Kind>& state, const MonitorProgram& program)
{
    auto& s = program.impl();
    auto& impl = *s.compiled;
    if (impl.monitors.empty())
        return true;
    // With durative actions the next happening may be at the state's time: the state is then no state of the trajectory
    // (PDDL 3 reads one state per time), and its formulas stay as they are, none false (or it would not have been made).
    if (impl.temporal)
        return true;
    const auto lock = std::lock_guard(s.lock);
    return for_each_time_case(
        impl,
        s,
        state.temporal_storage().parts(),
        [&](Clock& clock)
        {
            return for_each_monitor(
                state,
                impl,
                s,
                clock,
                [](Progression& progression, std::uint32_t formula)
                { return progression.holds_at_end(formula) || progression.advance(formula).now != false_id ? Truth::UNKNOWN : Truth::FALSE; },
                [&](const Impl::Monitor& monitor, std::span<const Valued> values, Truth fallback)
                { return monitor.preference.has_value() || aggregate(monitor.forall, values, 0, fallback, impl.objects.size()) != Truth::FALSE; });
        });
}

template<TaskKind Kind>
bool monitors_accept(const StateContext<Kind>& state, const MonitorProgram& program)
{
    auto& s = program.impl();
    auto& impl = *s.compiled;
    if (impl.monitors.empty())
        return true;
    const auto lock = std::lock_guard(s.lock);
    return for_each_time_case(impl,
                              s,
                              state.temporal_storage().parts(),
                              [&](Clock& clock)
                              {
                                  return for_each_monitor(state,
                                                          impl,
                                                          s,
                                                          clock,
                                                          ends_holding,
                                                          [&](const Impl::Monitor& monitor, std::span<const Valued> values, Truth fallback)
                                                          {
                                                              return monitor.preference.has_value()
                                                                     || aggregate(monitor.forall, values, 0, fallback, impl.objects.size()) == Truth::TRUE;
                                                          });
                              });
}

template<TaskKind Kind>
std::vector<ygg::float_t> preference_violations(const StateContext<Kind>& state, const MonitorProgram& program)
{
    auto& s = program.impl();
    auto result = std::vector<ygg::float_t>(state.task().task().preferences().size(), 0);
    for (const auto& count : state.monitor_storage().parts().counts)
        result.at(count.preference) += static_cast<ygg::float_t>(count.count);
    auto& impl = *s.compiled;
    if (impl.monitors.empty())
        return result;
    // The fewest violations over the schedules (each case of the time conditions read): the plan's schedule is chosen.
    const auto lock = std::lock_guard(s.lock);
    auto best = std::optional<std::vector<ygg::float_t>>();
    auto current = std::vector<ygg::float_t>();
    for_each_time_case(impl,
                       s,
                       state.temporal_storage().parts(),
                       [&](Clock& clock)
                       {
                           current = result;
                           for_each_monitor(state,
                                            impl,
                                            s,
                                            clock,
                                            ends_holding,
                                            [&](const Impl::Monitor& monitor, std::span<const Valued> values, Truth fallback)
                                            {
                                                if (monitor.preference.has_value())
                                                    current.at(*monitor.preference) +=
                                                        count_false(monitor.forall, values, 0, monitor.depth, fallback, impl.objects.size());
                                                return true;
                                            });
                           const auto sum = [](const std::vector<ygg::float_t>& values)
                           {
                               auto total = ygg::float_t { 0 };
                               for (const auto value : values)
                                   total += value;
                               return total;
                           };
                           if (!clock.failed && (!best.has_value() || sum(current) < sum(*best)))
                               best = current;
                           return false;
                       });
    return best.has_value() ? *best : result;
}

template MonitorProgram::MonitorProgram(const Task<GroundTag>& task);
template MonitorProgram::MonitorProgram(const Task<LiftedTag>& task);
template bool step_monitors(const StateContext<GroundTag>&, MonitorParts&, const MonitorProgram&, MonitorTime);
template bool step_monitors(const StateContext<LiftedTag>&, MonitorParts&, const MonitorProgram&, MonitorTime);
template void count_preference_violations(const StateContext<GroundTag>&,
                                          formalism::ConstraintListView,
                                          std::span<const std::uint32_t>,
                                          MonitorParts&,
                                          const MonitorProgram&);
template void count_preference_violations(const StateContext<LiftedTag>&,
                                          formalism::ConstraintListView,
                                          std::span<const std::uint32_t>,
                                          MonitorParts&,
                                          const MonitorProgram&);
template bool monitors_viable(const StateContext<GroundTag>&, const MonitorProgram&);
template bool monitors_viable(const StateContext<LiftedTag>&, const MonitorProgram&);
template bool monitors_accept(const StateContext<GroundTag>&, const MonitorProgram&);
template bool monitors_accept(const StateContext<LiftedTag>&, const MonitorProgram&);
template std::vector<ygg::float_t> preference_violations(const StateContext<GroundTag>&, const MonitorProgram&);
template std::vector<ygg::float_t> preference_violations(const StateContext<LiftedTag>&, const MonitorProgram&);
}
