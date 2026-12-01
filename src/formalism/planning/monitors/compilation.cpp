// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/planning/monitors/compilation.hpp"

#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/built_insert_instantiations.hpp"
#include "tyr/formalism/planning/domain_view.hpp"
#include "tyr/formalism/planning/grounder.hpp"
#include "tyr/formalism/planning/monitor_builder.hpp"
#include "tyr/formalism/planning/multi_constraint_view.hpp"
#include "tyr/formalism/planning/preference_constraint_view.hpp"
#include "tyr/formalism/planning/quantified_constraint_view.hpp"
#include "tyr/formalism/planning/state_constraint_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/repository.hpp"

#include <algorithm>
#include <array>
#include <boost/mp11/algorithm.hpp>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <tuple>
#include <urd/elements/children.hpp>
#include <variant>
#include <vector>
#include <yggdrasil/core/config.hpp>

namespace tyr::formalism::monitor
{
namespace
{
/// A monitor before it is interned.
template<TaskKind T>
struct Pending
{
    std::vector<std::uint8_t> universal;
    std::optional<urd::index<Preference>> preference;
    ygg::uint_t depth = 0;
    ygg::uint_t multiplicity = 1;
    Constraint<T> formula;
};

/// What makes two monitors one: all but their occurrences.
template<TaskKind T>
using Identity = std::tuple<Constraint<T>, std::optional<urd::index<Preference>>, ygg::uint_t, std::vector<std::uint8_t>>;

/// The monitors compiled so far, each once, in the order they first occurred.
template<TaskKind T>
struct Monitors
{
    std::vector<Pending<T>> pending;
    std::map<Identity<T>, std::size_t> positions;

    void add(Pending<T> monitor)
    {
        const auto [found, inserted] =
            positions.try_emplace(Identity<T> { monitor.formula, monitor.preference, monitor.depth, monitor.universal }, pending.size());
        if (inserted)
            pending.push_back(std::move(monitor));
        else
            pending[found->second].multiplicity += monitor.multiplicity;
    }
};

/// Marks in `read` the slots of a monitor's prefix that a state formula of `constraint` reads (a parameter of its atom
/// below the prefix's size).
void mark_read_slots(ConstraintView<LiftedTag> constraint, std::vector<bool>& read)
{
    std::visit(
        [&]<typename R>(const urd::index_view<R, Repository>& record)
        {
            if constexpr (std::same_as<R, StateConstraint<LiftedTag>>)
                for (const auto term : record.atom().terms())
                    if (const auto* parameter = std::get_if<ParameterPosition>(&term); parameter != nullptr && parameter->value < read.size())
                        read[parameter->value] = true;
            urd::for_each_child<ConstraintTypes<LiftedTag>, R>(record, [&](const auto& child) { mark_read_slots(child, read); });
        },
        constraint);
}

/// Removes the slots of a lifted monitor's prefix that none of its state formulas reads (a slot that is neither tracked
/// nor expanded): its later slots move down (substitute: the object put in the removed one's place appears nowhere); a
/// removed slot outside its preference multiplies its occurrences by the objects.
void drop_unread_slots(Pending<LiftedTag>& monitor, std::span<const urd::index<Object>> objects, Builder& builder, Repository& repository)
{
    if (objects.empty())
        return;
    auto read = std::vector<bool>(monitor.universal.size(), false);
    mark_read_slots(urd::resolve(monitor.formula, repository), read);
    const auto placeholder = std::array { objects.front() };
    for (auto slot = monitor.universal.size(); slot-- > 0;)
    {
        if (read[slot])
            continue;
        monitor.formula = substitute(urd::resolve(monitor.formula, repository), static_cast<std::uint32_t>(slot), placeholder, builder, repository);
        monitor.universal.erase(monitor.universal.begin() + static_cast<std::ptrdiff_t>(slot));
        if (slot < monitor.depth)
        {
            monitor.multiplicity *= objects.size();
            --monitor.depth;
        }
    }
}

/// Adds the monitors of a formula over the state trajectory under the prefix `universal` and the preference occurrence
/// `preference` (its slots from `depth` on): its conjuncts each (under universal quantifiers only), its leading
/// quantifiers its prefix, its leading preference its occurrence.
template<TaskKind T>
void add_monitors(ConstraintView<T> constraint,
                  std::vector<std::uint8_t> universal,
                  std::optional<urd::index<Preference>> preference,
                  ygg::uint_t depth,
                  std::span<const urd::index<Object>> objects,
                  Builder& builder,
                  Repository& repository,
                  Monitors<T>& out)
{
    const auto all_universal = std::ranges::all_of(universal, [](std::uint8_t slot) { return slot != 0; });
    if (const auto* conjunction = std::get_if<MultiConstraintView<T, AndTag>>(&constraint);
        conjunction != nullptr && !preference.has_value() && all_universal)
    {
        for (const auto operand : conjunction->operands())
            add_monitors(operand, universal, preference, depth, objects, builder, repository, out);
        return;
    }
    if constexpr (std::same_as<T, LiftedTag>)
    {
        if (const auto* quantified = std::get_if<QuantifiedConstraintView<T, ForallTag>>(&constraint))
        {
            universal.insert(universal.end(), quantified->variables().size(), 1);
            add_monitors(quantified->operand(), std::move(universal), preference, depth, objects, builder, repository, out);
            return;
        }
        if (const auto* quantified = std::get_if<QuantifiedConstraintView<T, ExistsTag>>(&constraint))
        {
            universal.insert(universal.end(), quantified->variables().size(), 0);
            add_monitors(quantified->operand(), std::move(universal), preference, depth, objects, builder, repository, out);
            return;
        }
    }
    if (const auto* named = std::get_if<PreferenceConstraintView<T>>(&constraint); named != nullptr && !preference.has_value())
    {
        const auto here = static_cast<ygg::uint_t>(universal.size());
        add_monitors(named->operand(), std::move(universal), named->preference().index(), here, objects, builder, repository, out);
        return;
    }
    auto monitor = Pending<T> { std::move(universal), preference, depth, 1, visit([](const auto& view) { return Constraint<T>(view.index()); }, constraint) };
    if constexpr (std::same_as<T, LiftedTag>)
        drop_unread_slots(monitor, objects, builder, repository);
    out.add(std::move(monitor));
}
}

template<TaskKind T>
MonitorViewList<T> compile_monitors(std::span<const ConstraintView<T>> constraints, std::span<const urd::index<Object>> objects, Builder& builder, Repository& repository)
{
    auto monitors = Monitors<T> {};
    for (const auto constraint : constraints)
        add_monitors<T>(constraint, {}, std::nullopt, 0, objects, builder, repository, monitors);
    auto result = MonitorViewList<T>();
    for (const auto& pending : monitors.pending)
    {
        auto monitor = checkout<Monitor<T>>(builder);
        monitor->universal.assign(pending.universal.begin(), pending.universal.end());
        monitor->preference = pending.preference;
        monitor->depth = pending.depth;
        monitor->multiplicity = pending.multiplicity;
        monitor->formula = pending.formula;
        result.push_back(repository.insert(*monitor, builder).first);
    }
    return result;
}

template<TaskKind T>
MonitorViewList<T> compile_monitors(TaskView<T> task, Repository& repository)
{
    auto builder = Builder();
    auto objects = std::vector<urd::index<Object>>();
    for (const auto constant : task.domain().constants())
        objects.push_back(constant.index());
    for (const auto object : task.objects())
        objects.push_back(object.index());
    auto constraints = std::vector<ConstraintView<T>>();
    if constexpr (std::same_as<T, LiftedTag>)
    {
        for (const auto constraint : task.domain().constraints())
            constraints.push_back(constraint);
        for (const auto constraint : task.constraints())
            constraints.push_back(constraint);
    }
    else
    {
        for (const auto constraint : task.ground_constraints())
            constraints.push_back(constraint);
    }
    return compile_monitors<T>(constraints, objects, builder, repository);
}

template MonitorViewList<LiftedTag> compile_monitors(TaskView<LiftedTag> task, Repository& repository);
template MonitorViewList<GroundTag> compile_monitors(TaskView<GroundTag> task, Repository& repository);
template MonitorViewList<LiftedTag>
compile_monitors(std::span<const ConstraintView<LiftedTag>> constraints, std::span<const urd::index<Object>> objects, Builder& builder, Repository& repository);
template MonitorViewList<GroundTag>
compile_monitors(std::span<const ConstraintView<GroundTag>> constraints, std::span<const urd::index<Object>> objects, Builder& builder, Repository& repository);
}
