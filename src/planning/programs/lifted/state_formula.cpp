// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/planning/programs/lifted/state_formula.hpp"

#include "../common.hpp"
#include "../layered_program.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/built_insert_instantiations.hpp"
#include "tyr/formalism/conjunctive_condition_view.hpp"
#include "tyr/formalism/datalog/program_builder.hpp"
#include "tyr/formalism/datalog/program_view.hpp"
#include "tyr/formalism/datalog/rule_view.hpp"
#include "tyr/formalism/grounding_context.hpp"
#include "tyr/formalism/parameter_position.hpp"
#include "tyr/formalism/planning/planning_task.hpp"
#include "tyr/formalism/planning/state_constraint_view.hpp"
#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/repository.hpp"

#include <algorithm>
#include <boost/mp11/algorithm.hpp>
#include <cstddef>
#include <cstdint>
#include <fmt/format.h>
#include <urd/elements/children.hpp>
#include <urd/elements/copy.hpp>
#include <variant>
#include <vector>

namespace tyr::planning
{
namespace
{
/// Appends the positions below `limit` that a record of a condition reads (an atom's or a function term's parameters),
/// each once, in the order they are read.
template<typename R>
void read_positions(urd::index_view<R, formalism::Repository> record, std::uint32_t limit, std::vector<std::uint32_t>& out)
{
    if constexpr (boost::mp11::mp_contains<formalism::AtomTypes<LiftedTag>, R>::value
                  || boost::mp11::mp_contains<formalism::FunctionTermTypes<LiftedTag>, R>::value)
        for (const auto term : record.terms())
            if (const auto* parameter = std::get_if<formalism::ParameterPosition>(&term);
                parameter != nullptr && parameter->value < limit && std::ranges::find(out, parameter->value) == out.end())
                out.push_back(parameter->value);
    urd::for_each_child<formalism::FormulaRecordTypes<LiftedTag>, R>(record, [&](const auto& child) { read_positions(child, limit, out); });
}

/// Appends the state formulas of a formula, each once, in preorder.
template<typename R>
void collect_states(urd::index_view<R, formalism::Repository> record, std::vector<formalism::StateConstraintView<LiftedTag>>& out)
{
    if constexpr (std::same_as<R, formalism::StateConstraint<LiftedTag>>)
    {
        if (std::ranges::find(out, record) == out.end())
            out.push_back(record);
    }
    urd::for_each_child<formalism::ConstraintTypes<LiftedTag>, R>(record, [&](const auto& child) { collect_states(child, out); });
}

/// The program: the task's symbols and a rule per state formula of each monitor with a prefix, its condition copied into
/// the program's repository.
auto create_state_formula_program(formalism::TaskView<LiftedTag> task,
                                  std::span<const formalism::MonitorView<LiftedTag>> monitors,
                                  StateFormulaProgram::Candidates& candidates,
                                  formalism::Repository& repository)
{
    auto builder = formalism::Builder();
    auto program = formalism::checkout<formalism::Program<LiftedTag>>(builder);

    translate_task_symbols(task, *program);

    auto count = std::size_t { 0 };
    for (const auto monitor : monitors)
    {
        // Without a prefix it tracks no binding: no candidates.
        if (monitor.universal().empty())
            continue;
        const auto limit = static_cast<std::uint32_t>(monitor.width() + monitor.universal().size());
        auto states = std::vector<formalism::StateConstraintView<LiftedTag>>();
        std::visit([&](const auto& record) { collect_states(record, states); }, monitor.formula());
        for (const auto state : states)
        {
            const auto condition = repository.view(urd::copy(state.condition(), repository, builder));
            auto positions = std::vector<std::uint32_t>();
            read_positions(condition, limit, positions);

            auto predicate = formalism::checkout<formalism::Predicate<formalism::DerivedTag>>(builder);
            predicate->name = fmt::format("tyr-monitor-{}-{}", monitor.index().value, count++);
            predicate->arity = static_cast<ygg::uint_t>(positions.size());
            const auto head_predicate = repository.insert(*predicate, builder).first;
            program->derived_predicates.push_back(head_predicate);

            // The rule: over the condition's variables, its body the condition, its head the positions it reads.
            auto rule = formalism::checkout<formalism::Rule<LiftedTag>>(builder);
            for (const auto variable : condition.variables())
                rule->variables.push_back(variable);
            rule->body = condition;
            auto parameters = formalism::checkout<formalism::Parameters>(builder);
            parameters->variables = rule->variables;
            auto head = formalism::checkout<formalism::Atom<LiftedTag, formalism::DerivedTag>>(builder);
            head->parameters = repository.insert(*parameters, builder).first;
            head->predicate = head_predicate;
            for (const auto position : positions)
                head->terms.emplace_back() = formalism::Term(formalism::ParameterPosition(position));
            rule->derived_heads.push_back(repository.insert(*head, builder).first);
            program->rules.push_back(repository.insert(*rule, builder).first);

            candidates.emplace(head_predicate.index(), StateFormulaProgram::Candidate { monitor.index(), std::move(positions) });
        }
    }
    return repository.insert(*program, builder).first;
}

auto create_state_formula_datalog_program(const formalism::PlanningTask<LiftedTag>& planning_task,
                                          std::span<const formalism::MonitorView<LiftedTag>> monitors,
                                          StateFormulaProgram::Candidates& candidates)
{
    auto repository = layer_over(planning_task.repository());
    const auto program = create_state_formula_program(planning_task.task(), monitors, candidates, *repository);

    auto rules = datalog::RuleMapping {};
    auto result = transform(LayeredProgram { program, std::move(repository) }, rules, decompose_static_literals_pass());
    return datalog::Program<LiftedTag>(result.program, std::move(result.repository));
}
}

StateFormulaProgram::StateFormulaProgram(const formalism::PlanningTask<LiftedTag>& task, std::span<const formalism::MonitorView<LiftedTag>> monitors) :
    m_candidates(),
    m_datalog_program(create_state_formula_datalog_program(task, monitors, m_candidates))
{
}

const StateFormulaProgram::Candidates& StateFormulaProgram::candidates() const noexcept { return m_candidates; }

datalog::Program<LiftedTag>& StateFormulaProgram::datalog_program() noexcept { return m_datalog_program; }

const datalog::Program<LiftedTag>& StateFormulaProgram::datalog_program() const noexcept { return m_datalog_program; }
}
