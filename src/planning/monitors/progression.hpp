// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_SRC_PLANNING_MONITORS_PROGRESSION_HPP_
#define TYR_SRC_PLANNING_MONITORS_PROGRESSION_HPP_

#include "clock.hpp"

// Progressing a formula through a state: the step (Step), each operator's rule (Rule<Tag>), a formula's truth.
// Private to monitor_program.cpp (one translation unit, its anonymous namespace).

namespace tyr::planning
{

namespace
{

/// A state formula's value in a binding (`holds`: its condition holds in the state), or where none holds (`holds` none).
template<TaskKind Kind>
struct LeafValue
{
    bool (*holds)(const void* leaves, f::ConjunctiveConditionView<Kind> condition, std::span<const std::uint32_t> binding) = nullptr;
    const void* leaves = nullptr;
    std::span<const std::uint32_t> binding;

    bool operator()(f::ConjunctiveConditionView<Kind> condition) const { return holds != nullptr && holds(leaves, condition, binding); }
};

template<TaskKind Kind, typename O>
struct Rule;

/// Progresses formulas through one state, for one binding of a monitor's quantifier prefix (`width` slots): each record
/// by the template of its shape, an operator that its shape's template does not decide by its rule (Rule<O>), the
/// anchors of the terms read and made in `anchors` (appended to). At the end of the trajectory (final) nothing follows
/// the state: the formula progressed is a constant, whether it holds. The records it makes are inserted into the
/// program's repository (one found is not inserted again).
template<TaskKind Kind>
class Step
{
public:
    using Formula = planning::Formula<Kind>;
    using Term = planning::Term<Kind>;
    using Advanced = planning::Advanced<Kind>;

    Step(const Shared<Kind>& shared, typename MonitorProgram<Kind>::Impl& impl, Clock& clock, Anchors& anchors, std::uint32_t width, LeafValue<Kind> leaf) :
        m_shared(&shared),
        m_impl(&impl),
        m_clock(&clock),
        m_anchors(&anchors),
        m_width(width),
        m_leaf(leaf)
    {
    }

    [[nodiscard]] Term top() const noexcept { return Term { m_shared->top, 0, 0 }; }
    [[nodiscard]] Term bottom() const noexcept { return Term { m_shared->bottom, 0, 0 }; }
    [[nodiscard]] bool final() const noexcept { return m_final; }
    [[nodiscard]] std::span<const Anchor> anchors(const Term& term) const { return std::span<const Anchor>(*m_anchors).subspan(term.first, term.count); }

    /// Whether two terms are the same formula with the same anchors.
    [[nodiscard]] bool same(const Term& lhs, const Term& rhs) const
    { return lhs.formula == rhs.formula && std::ranges::equal(anchors(lhs), anchors(rhs)); }

    [[nodiscard]] f::ConstraintView<Kind> view(const Formula& formula) const
    { return visit([&](const auto& index) -> f::ConstraintView<Kind> { return m_shared->repository->view(index); }, formula); }

    static Formula formula_of(const f::ConstraintView<Kind>& view)
    { return std::visit([](const auto& record) { return Formula(record.index()); }, view); }

    /// A formula with `anchors` (copied into the step's).
    Term term(const Formula& formula, std::span<const Anchor> anchors)
    {
        const auto first = static_cast<std::uint32_t>(m_anchors->size());
        m_anchors->insert(m_anchors->end(), anchors.begin(), anchors.end());
        return Term { formula, first, static_cast<std::uint32_t>(anchors.size()) };
    }

    Advanced advance(const Term& term)
    {
        auto cursor = term.first;
        return std::visit([&](const auto& record) { return advance(record, cursor); }, view(term.formula));
    }

    Advanced advance(const f::ConstraintView<Kind>& view, std::uint32_t& cursor)
    { return std::visit([&](const auto& record) { return advance(record, cursor); }, view); }

    /// Whether the formula holds of the trajectory ending at the state.
    bool ends(const Term& term)
    {
        m_final = true;
        const auto holds = advance(term).now.formula == m_shared->top;
        m_final = false;
        return holds;
    }

    /// The continuation `make()` of a formula, or, at the end, what an eventually (`Exists`) or always has on no state.
    template<bool Exists, typename Make>
    Term rest(Make make)
    {
        if (m_final)
            return Exists ? bottom() : top();
        return make();
    }

    /**
     * The templates of the shapes: each reads its anchor and advances its operands, its operator's rule the rest.
     */

    Advanced advance(const f::StateConstraintView<Kind>& view, std::uint32_t& /*cursor*/)
    { return { m_leaf(view.condition()) ? top() : bottom(), Term { Formula(view.index()), 0, 0 } }; }

    template<f::MultiConstraintOperator O>
    Advanced advance(const f::MultiConstraintView<Kind, O>& view, std::uint32_t& cursor)
    {
        auto nows = m_impl->buffers.template draw<std::vector<Term>>();
        auto kepts = m_impl->buffers.template draw<std::vector<Term>>();
        for (const auto operand : view.operands())
        {
            const auto advanced = advance(operand, cursor);
            nows->push_back(advanced.now);
            kepts->push_back(advanced.kept);
        }
        return { junction<O>(*nows), junction<O>(*kepts) };
    }

    /// A quantifier inside a formula: its instances, one per binding of its variables to the objects (its variables the
    /// first slots after the monitor's prefix: those of quantifiers around it are bound already), each with its
    /// formula's anchors; one over a past operator keeps a memory per instance.
    template<f::QuantifiedConstraintOperator O>
    Advanced advance(const f::QuantifiedConstraintView<Kind, O>& view, std::uint32_t& cursor)
    {
        using J = std::conditional_t<std::same_as<O, f::ForallTag>, f::AndTag, f::OrTag>;
        const auto first = cursor;
        const auto count = slots(view.operand());
        cursor += count;
        auto nows = m_impl->buffers.template draw<std::vector<Term>>();
        auto kepts = m_impl->buffers.template draw<std::vector<Term>>();
        const auto& objects = m_shared->objects;
        auto choice = m_impl->buffers.template draw<List>();
        auto binding = m_impl->buffers.template draw<urd::flat_vector<urd::index<f::Object>>>();
        choice->assign(view.variables().size(), 0);
        for (auto more = !objects.empty() || choice->empty(); more;)
        {
            binding->clear();
            for (const auto object : *choice)
                binding->push_back(objects[object]);
            const auto advanced = advance(Term { f::substitute(view.operand(), m_width, std::span<const urd::index<f::Object>>(binding->begin(), binding->end()), m_impl->builders, *m_shared->repository), first, count });
            nows->push_back(advanced.now);
            kepts->push_back(advanced.kept);
            auto position = std::size_t { 0 };
            while (position < choice->size() && ++(*choice)[position] == objects.size())
                (*choice)[position++] = 0;
            more = position < choice->size();
        }
        return { junction<J>(*nows), has_past(view.operand()) ? junction<J>(*kepts) : Term { Formula(view.index()), first, count } };
    }

    template<f::UnaryConstraintOperator O>
    Advanced advance(const f::UnaryConstraintView<Kind, O>& view, std::uint32_t& cursor)
    {
        const auto anchor = own_anchor<f::UnaryConstraint<Kind, O>>(cursor);
        const auto operand = advance(view.operand(), cursor);
        if constexpr (std::same_as<O, f::AlwaysTag> || std::same_as<O, f::SometimeTag>)
            return timed<eventually_v<O>>(Window {}, constant(eventually_v<O>), operand, [&](const Window&) { return node<f::UnaryConstraint<Kind, O>>(written_anchor, { operand.kept }, operand.kept.formula); });
        else
            return Rule<Kind, O>::advance(*this, anchor, operand);
    }

    template<f::BinaryConstraintOperator O>
    Advanced advance(const f::BinaryConstraintView<Kind, O>& view, std::uint32_t& cursor)
    {
        const auto left = advance(view.left_operand(), cursor);
        return Rule<Kind, O>::advance(*this, left, advance(view.right_operand(), cursor));
    }

    template<f::BoundedConstraintOperator O>
    Advanced advance(const f::BoundedConstraintView<Kind, O>& view, std::uint32_t& cursor)
    {
        const auto window = window_of(view, own_anchor<f::BoundedConstraint<Kind, O>>(cursor));
        const auto operand = advance(view.operand(), cursor);
        // within (eventually in [0, bound]), hold-after (always after bound: an always once that is inside for good).
        return timed<eventually_v<O>>(window,
                                      constant(eventually_v<O>),
                                      operand,
                                      [&](const Window& over)
                                      {
                                          if (!eventually_v<O> && over.untimed())
                                              return node<f::UnaryConstraint<Kind, f::AlwaysTag>>(written_anchor, { operand.kept }, operand.kept.formula);
                                          return node<f::BoundedConstraint<Kind, O>>(over.anchor, { operand.kept }, eventually_v<O> ? over.upper : over.lower, operand.kept.formula);
                                      });
    }

    template<f::BoundedBinaryConstraintOperator O>
    Advanced advance(const f::BoundedBinaryConstraintView<Kind, O>& view, std::uint32_t& cursor)
    {
        const auto left = advance(view.left_operand(), cursor);
        return Rule<Kind, O>::advance(*this, view, left, advance(view.right_operand(), cursor));
    }

    /// hold-during (always over its window), once and historically (since and triggers with a constant left side).
    template<f::IntervalConstraintOperator O>
    Advanced advance(const f::IntervalConstraintView<Kind, O>& view, std::uint32_t& cursor)
    {
        const auto window = window_of(view, own_anchor<f::IntervalConstraint<Kind, O>>(cursor));
        const auto operand = advance(view.operand(), cursor);
        const auto make = [&](const Window& over, const Term& /*left*/, const Term& right)
        { return node<f::IntervalConstraint<Kind, O>>(over.anchor, { right }, over.lower, over.upper, right.formula); };
        if constexpr (past_v<O>)
            return past<eventually_v<O>>(window, constant(eventually_v<O>), operand, make);
        else
            return timed<false>(window, constant(false), operand, [&](const Window& over) { return make(over, operand.kept, operand.kept); });
    }

    template<f::IntervalBinaryConstraintOperator O>
    Advanced advance(const f::IntervalBinaryConstraintView<Kind, O>& view, std::uint32_t& cursor)
    {
        const auto window = window_of(view, own_anchor<f::IntervalBinaryConstraint<Kind, O>>(cursor));
        const auto left = advance(view.left_operand(), cursor);
        const auto right = advance(view.right_operand(), cursor);
        const auto make = [&](const Window& over, const Term& left_kept, const Term& right_kept)
        { return node<f::IntervalBinaryConstraint<Kind, O>>(over.anchor, { left_kept, right_kept }, over.lower, over.upper, left_kept.formula, right_kept.formula); };
        if constexpr (past_v<O>)
            return past<eventually_v<O>>(window, left, right, make);
        else
            return timed<eventually_v<O>>(window, left, right, [&](const Window& over) { return make(over, left.kept, right.kept); });
    }

    /// A preference inside a formula (not at its top): its formula, its violations not counted apart.
    Advanced advance(const f::PreferenceConstraintView<Kind>& view, std::uint32_t& cursor) { return advance(view.operand(), cursor); }

    /**
     * What the shapes and rules share
     */

    [[nodiscard]] Advanced constant(bool value) const { return value ? Advanced { top(), top() } : Advanced { bottom(), bottom() }; }

    /// An eventually (until: `Exists`) or always (release) over `window`, `make(window)` its instance over a window: its
    /// right side where the window is open now, its left side otherwise, then its instance at the next position unless
    /// the window ends; its instance is decided where its right side decides it.
    template<bool Exists, typename Make>
    Advanced timed(const Window& window, const Advanced& left, const Advanced& right, Make make)
    {
        const auto identity = Exists ? bottom() : top();
        const auto instance = [&](const Window& over)
        {
            if (right.kept.formula == identity.formula || (over.untimed() && right.kept.formula == (Exists ? m_shared->top : m_shared->bottom)))
                return right.kept;
            return make(over);
        };
        const auto live = window.anchor == written_anchor && m_clock->temporal && !window.untimed() ? m_clock->anchored(window) : window;
        const auto place = m_clock->place(live);
        const auto continued = m_clock->next(live);
        const auto rest = place == Place::ABOVE || m_clock->past(continued) || m_final ? identity : instance(continued);
        const auto here = place == Place::INSIDE ? right.now : identity;
        return { junction<Exists>({ here, junction<!Exists>({ left.now, rest }) }), instance(window) };
    }

    /// A since (`Exists`: an occurrence of its right side inside its window, its left side holding since) or a triggers
    /// (its dual) over `window`: as written (anchor 0) the occurrence here is made a memory entry (the same record,
    /// anchored here) that it keeps beside itself; an entry carries its occurrence's formula on, its left side conjoined
    /// (disjoined), until its window is past. `make(window, left, right)` makes the record.
    template<bool Exists, typename Make>
    Advanced past(const Window& window, const Advanced& left, const Advanced& right, Make make)
    {
        const auto identity = Exists ? bottom() : top();
        if (window.anchor == written_anchor)
        {
            const auto entry = m_clock->anchored(window);
            const auto here = m_clock->place(entry) == Place::INSIDE ? right.now : identity;
            const auto memory = right.now.formula == identity.formula ? identity : make(entry, left.kept, right.now);
            return { here, junction<Exists>({ make(window, left.kept, right.kept), memory }) };
        }
        const auto continued = m_clock->next(window);
        const auto formula = junction<!Exists>({ left.now, right.now });
        if (formula.formula == identity.formula || m_clock->past(continued))
            return { identity, identity };
        return { m_clock->place(continued) == Place::INSIDE ? formula : identity, make(continued, left.kept, formula) };
    }

    /**
     * Making records (inserted into the program's repository, simplified where a connective or a constant decides them)
     */

    /// The record of R its constructor makes of `args`.
    template<typename R, typename... Args>
    Formula make(const Args&... args)
    {
        auto record = urd::data<R>(args...);
        return Formula(m_shared->repository->insert(record).first.index());
    }

    /// A term of the record of R made of `args`: its own anchor `anchor` where it has one, then its operands' anchors.
    template<typename R, typename... Args>
    Term node(Anchor anchor, std::initializer_list<Term> operands, const Args&... args)
    {
        const auto formula = make<R>(args...);
        const auto first = static_cast<std::uint32_t>(m_anchors->size());
        if constexpr (AnchoredRecord<R>)
            m_anchors->push_back(anchor);
        for (const auto& operand : operands)
            for (auto i = operand.first; i < operand.first + operand.count; ++i)
            {
                const auto value = (*m_anchors)[i];
                m_anchors->push_back(value);
            }
        return Term { formula, first, static_cast<std::uint32_t>(m_anchors->size()) - first };
    }

    template<f::MultiConstraintOperator O>
    Term junction(std::span<const Term> operands)
    {
        const auto& absorbing = std::same_as<O, f::AndTag> ? m_shared->bottom : m_shared->top;
        auto flat = m_impl->buffers.template draw<std::vector<Term>>();
        for (const auto& operand : operands)
        {
            if (operand.formula == absorbing)
                return Term { absorbing, 0, 0 };
            if (const auto* same_kind = cista::get_if<urd::index<f::MultiConstraint<Kind, O>>>(operand.formula))
            {
                auto cursor = operand.first;
                for (const auto child : m_shared->repository->view(*same_kind).operands())
                {
                    const auto count = slots(child);
                    flat->push_back(Term { formula_of(child), cursor, count });
                    cursor += count;
                }
            }
            else
                flat->push_back(operand);
        }
        const auto less = [&](const Term& lhs, const Term& rhs)
        {
            if (lhs.formula != rhs.formula)
                return lhs.formula < rhs.formula;
            return std::ranges::lexicographical_compare(anchors(lhs), anchors(rhs));
        };
        std::ranges::sort(*flat, less);
        flat->erase(std::unique(flat->begin(), flat->end(), [&](const Term& lhs, const Term& rhs) { return same(lhs, rhs); }), flat->end());
        if (flat->size() == 1)
            return flat->front();
        auto record = f::checkout<f::MultiConstraint<Kind, O>>(m_impl->builders);
        record->operands.clear();
        const auto first = static_cast<std::uint32_t>(m_anchors->size());
        for (const auto& operand : *flat)
        {
            record->operands.emplace_back() = operand.formula;
            for (auto i = operand.first; i < operand.first + operand.count; ++i)
            {
                const auto value = (*m_anchors)[i];
                m_anchors->push_back(value);
            }
        }
        const auto formula = Formula(m_shared->repository->insert(*record, m_impl->builders).first.index());
        return Term { formula, first, static_cast<std::uint32_t>(m_anchors->size()) - first };
    }

    /// A disjunction (`Exists`) or a conjunction.
    template<bool Exists>
    Term junction(std::initializer_list<Term> operands)
    {
        using O = std::conditional_t<Exists, f::OrTag, f::AndTag>;
        return junction<O>(std::span<const Term>(operands.begin(), operands.size()));
    }

    Term negation(const Term& operand)
    {
        if (operand.formula == m_shared->top || operand.formula == m_shared->bottom)
            return operand.formula == m_shared->top ? bottom() : top();
        if (const auto* negated = cista::get_if<urd::index<f::UnaryConstraint<Kind, f::NotTag>>>(operand.formula))
            return Term { formula_of(m_shared->repository->view(*negated).operand()), operand.first, operand.count };
        return Term { make<f::UnaryConstraint<Kind, f::NotTag>>(operand.formula), operand.first, operand.count };
    }

    /**
     * Reading records
     */

    /// The anchors a formula has (its operators that have one).
    std::uint32_t slots(const f::ConstraintView<Kind>& view) const
    {
        return std::visit(
            [&]<typename R>(const urd::index_view<R, f::Repository>& record)
            {
                auto count = std::uint32_t { AnchoredRecord<R> ? 1U : 0U };
                urd::for_each_child<f::ConstraintTypes<Kind>, R>(record, [&](const auto& child) { count += slots(child); });
                return count;
            },
            view);
    }

    /// Whether a formula has a past operator.
    bool has_past(const f::ConstraintView<Kind>& view) const
    {
        return std::visit(
            [&]<typename R>(const urd::index_view<R, f::Repository>& record)
            {
                auto found = PastRecord<R>;
                urd::for_each_child<f::ConstraintTypes<Kind>, R>(record, [&](const auto& child) { found = found || has_past(child); });
                return found;
            },
            view);
    }

private:
    /// The anchor of a record of R (one it has: AnchoredRecord), read at `cursor`; written_anchor otherwise.
    template<typename R>
    Anchor own_anchor(std::uint32_t& cursor) const
    {
        if constexpr (AnchoredRecord<R>)
            return (*m_anchors)[cursor++];
        else
            return written_anchor;
    }

    const Shared<Kind>* m_shared;
    typename MonitorProgram<Kind>::Impl* m_impl;
    Clock* m_clock;
    Anchors* m_anchors;
    std::uint32_t m_width;
    LeafValue<Kind> m_leaf;
    bool m_final = false;
};

/**
 * The rules of the operators their shape's template does not decide: what each makes of its anchor and its operands
 * advanced.
 */

template<TaskKind Kind>
struct Rule<Kind, f::NotTag>
{
    static Advanced<Kind> advance(Step<Kind>& step, Anchor /*anchor*/, const Advanced<Kind>& operand)
    { return { step.negation(operand.now), step.negation(operand.kept) }; }
};

/// at-end φ: φ at the last position (it waits with φ's memory).
template<TaskKind Kind>
struct Rule<Kind, f::AtEndTag>
{
    static Advanced<Kind> advance(Step<Kind>& step, Anchor /*anchor*/, const Advanced<Kind>& operand)
    {
        const auto decided = operand.kept.formula == step.top().formula || operand.kept.formula == step.bottom().formula;
        const auto kept = decided ? operand.kept : step.template node<f::UnaryConstraint<Kind, f::AtEndTag>>(written_anchor, { operand.kept }, operand.kept.formula);
        return { step.final() ? operand.now : kept, kept };
    }
};

/// at-most-once φ: before φ held (anchor 0), φ holds now (then: while φ holds, anchor 1) or not; while it holds, it
/// holds on or never again.
template<TaskKind Kind>
struct Rule<Kind, f::AtMostOnceTag>
{
    static Advanced<Kind> advance(Step<Kind>& step, Anchor anchor, const Advanced<Kind>& operand)
    {
        using AtMostOnce = f::UnaryConstraint<Kind, f::AtMostOnceTag>;
        const auto kept = step.template node<AtMostOnce>(anchor, { operand.kept }, operand.kept.formula);
        if (step.final())
            return { step.top(), kept };
        const auto during = step.template node<AtMostOnce>(instance_anchor, { operand.kept }, operand.kept.formula);
        const auto never = step.negation(operand.kept);
        const auto other = anchor == written_anchor ? step.template node<AtMostOnce>(written_anchor, { operand.kept }, operand.kept.formula) :
                                         step.template node<f::UnaryConstraint<Kind, f::AlwaysTag>>(written_anchor, { never }, never.formula);
        return { step.template junction<true>({ step.template junction<false>({ operand.now, during }), step.template junction<false>({ step.negation(operand.now), other }) }), kept };
    }
};

/// next φ, weak-next φ: φ from the next position on (a next one required, or none ending it).
template<TaskKind Kind, typename O, bool Weak>
struct NextRule
{
    static Advanced<Kind> advance(Step<Kind>& step, Anchor /*anchor*/, const Advanced<Kind>& operand)
    {
        const auto decided = Weak ? step.top() : step.bottom();
        const auto kept = operand.kept.formula == decided.formula ? decided : step.template node<f::UnaryConstraint<Kind, O>>(written_anchor, { operand.kept }, operand.kept.formula);
        return { step.final() ? decided : operand.kept, kept };
    }
};

template<TaskKind Kind>
struct Rule<Kind, f::NextTag> : NextRule<Kind, f::NextTag, false>
{
};

template<TaskKind Kind>
struct Rule<Kind, f::WeakNextTag> : NextRule<Kind, f::WeakNextTag, true>
{
};

/// yesterday φ, weak-yesterday φ: false (true) at the first position; as written (anchor 0) it keeps beside itself an
/// entry (anchor 1) whose operand is φ's formula here, which is its value at the next position only.
template<TaskKind Kind, typename O, bool Weak>
struct YesterdayRule
{
    static Advanced<Kind> advance(Step<Kind>& step, Anchor anchor, const Advanced<Kind>& operand)
    {
        const auto identity = Weak ? step.top() : step.bottom();
        if (anchor != written_anchor)
            return { operand.now, identity };
        const auto entry = operand.now.formula == identity.formula ? identity : step.template node<f::UnaryConstraint<Kind, O>>(instance_anchor, { operand.now }, operand.now.formula);
        return { identity, step.template junction<!Weak>({ step.template node<f::UnaryConstraint<Kind, O>>(written_anchor, { operand.kept }, operand.kept.formula), entry }) };
    }
};

template<TaskKind Kind>
struct Rule<Kind, f::YesterdayTag> : YesterdayRule<Kind, f::YesterdayTag, false>
{
};

template<TaskKind Kind>
struct Rule<Kind, f::WeakYesterdayTag> : YesterdayRule<Kind, f::WeakYesterdayTag, true>
{
};

/// sometime-after φ ψ: wherever φ holds, ψ then or later.
template<TaskKind Kind>
struct Rule<Kind, f::SometimeAfterTag>
{
    static Advanced<Kind> advance(Step<Kind>& step, const Advanced<Kind>& left, const Advanced<Kind>& right)
    {
        const auto kept = step.template node<f::BinaryConstraint<Kind, f::SometimeAfterTag>>(written_anchor, { left.kept, right.kept }, left.kept.formula, right.kept.formula);
        const auto later = step.template rest<true>(
            [&]
            {
                if (right.kept.formula == step.top().formula)
                    return right.kept;
                return step.template node<f::UnaryConstraint<Kind, f::SometimeTag>>(written_anchor, { right.kept }, right.kept.formula);
            });
        return { step.template junction<false>({ step.template junction<true>({ step.negation(left.now), right.now, later }), step.template rest<false>([&] { return kept; }) }),
                 kept };
    }
};

/// sometime-before φ ψ: φ not before ψ held.
template<TaskKind Kind>
struct Rule<Kind, f::SometimeBeforeTag>
{
    static Advanced<Kind> advance(Step<Kind>& step, const Advanced<Kind>& left, const Advanced<Kind>& right)
    {
        const auto kept = step.template node<f::BinaryConstraint<Kind, f::SometimeBeforeTag>>(written_anchor, { left.kept, right.kept }, left.kept.formula, right.kept.formula);
        return { step.template junction<false>({ step.negation(left.now), step.template junction<true>({ right.now, step.template rest<false>([&] { return kept; }) }) }), kept };
    }
};

/// always-within d φ ψ: wherever φ holds, ψ within d of it.
template<TaskKind Kind>
struct Rule<Kind, f::AlwaysWithinTag>
{
    static Advanced<Kind> advance(Step<Kind>& step, const auto& view, const Advanced<Kind>& left, const Advanced<Kind>& right)
    {
        const auto kept =
            step.template node<f::BoundedBinaryConstraint<Kind, f::AlwaysWithinTag>>(written_anchor, { left.kept, right.kept }, view.bound(), left.kept.formula, right.kept.formula);
        const auto deadline = step.template timed<true>(Window { 0, view.bound(), false, false, written_anchor },
                                               step.constant(true),
                                               right,
                                               [&](const Window& over)
                                               { return step.template node<f::BoundedConstraint<Kind, f::WithinTag>>(over.anchor, { right.kept }, over.upper, right.kept.formula); });
        return { step.template junction<false>({ step.template junction<true>({ step.negation(left.now), deadline.now }), step.template rest<false>([&] { return kept; }) }), kept };
    }
};

template<TaskKind Kind>
Truth truth_of(const Shared<Kind>& shared, const Formula<Kind>& formula)
{ return formula == shared.bottom ? Truth::FALSE : (formula == shared.top ? Truth::TRUE : Truth::UNKNOWN); }

}

}

#endif
