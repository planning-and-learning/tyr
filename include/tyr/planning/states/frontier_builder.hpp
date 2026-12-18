// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_FRONTIER_BUILDER_HPP_
#define TYR_PLANNING_STATES_FRONTIER_BUILDER_HPP_

#include "tyr/planning/declarations.hpp"
#include "tyr/planning/states/frontier_data.hpp"
#include "tyr/planning/states/happening.hpp"
#include "tyr/planning/states/timeline_parts.hpp"

#include <algorithm>
#include <cstdint>
#include <initializer_list>
#include <span>
#include <tuple>
#include <urd/elements/children.hpp>
#include <urd/elements/concepts.hpp>
#include <urd/elements/pack.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>

namespace urd
{

/// A frontier being built (frontier_data.hpp): it records each happening; its timeline orders a new one after what it
/// interferes with (Timeline's order). Its entries stay grouped by variable (and by term): of_variable and of_term give
/// a run.
template<typename C>
struct builder<::tyr::planning::Frontier, C>
{
    // NOLINTBEGIN(cppcoreguidelines-non-private-member-variables-in-classes): its record's members.
    urd::Store<urd::sequence<::tyr::planning::VariableEntry>> variables;
    urd::Store<urd::sequence<::tyr::planning::TermEntry>> terms;
    urd::Store<urd::sequence<::tyr::planning::Timepoint>> every_readers;

    // NOLINTEND(cppcoreguidelines-non-private-member-variables-in-classes)

    /// The entries of `variable`: its frontier.
    [[nodiscard]] std::span<const ::tyr::planning::VariableEntry> of_variable(urd::index<::tyr::formalism::FDRVariable<::tyr::formalism::FluentTag>> variable) const
    { return std::ranges::equal_range(variables, variable, {}, &::tyr::planning::VariableEntry::variable); }

    /// The entries of `term`: its frontier.
    [[nodiscard]] std::span<const ::tyr::planning::TermEntry> of_term(urd::index<::tyr::formalism::FunctionTerm<::tyr::GroundTag, ::tyr::formalism::FluentTag>> term) const
    { return std::ranges::equal_range(terms, term, {}, &::tyr::planning::TermEntry::term); }

    /// Records `happening` at `now`: what it writes has it as its writer alone, and it reads what it reads.
    void record(const ::tyr::planning::Happening& happening, ::tyr::planning::Timepoint now)
    {
        using ::tyr::planning::FrontierRole;
        const auto& effects = happening.effects;
        const auto rewritten_variables = std::ranges::remove_if(variables, [&](const ::tyr::planning::VariableEntry& entry) { return effects.writes(entry.variable); });
        variables.erase(rewritten_variables.begin(), rewritten_variables.end());
        const auto rewritten_terms = std::ranges::remove_if(terms, [&](const ::tyr::planning::TermEntry& entry) { return effects.writes(entry.term); });
        terms.erase(rewritten_terms.begin(), rewritten_terms.end());
        for (const auto variable : effects.written_variables())
            variables.push_back(::tyr::planning::VariableEntry { variable, FrontierRole::Writer, now });
        for (const auto variable : happening.reads.variables)
            if (!effects.writes(variable))
                variables.push_back(::tyr::planning::VariableEntry { variable, FrontierRole::Reader, now });
        if (happening.reads.every_variable)
            every_readers.push_back(now);
        for (const auto term : effects.written_terms())
            terms.push_back(::tyr::planning::TermEntry { term, FrontierRole::Writer, now });
        for (const auto term : happening.reads.terms)
            if (!effects.writes(term))
                terms.push_back(::tyr::planning::TermEntry { term, FrontierRole::Reader, now });
        regroup();
    }

    /// Records the over-all reads of an end at `now` (its FDR variables): a later writer of one comes no earlier than it.
    void end_invariants(const ::tyr::planning::Happening& happening, ::tyr::planning::Timepoint now)
    {
        for (const auto variable : happening.over_all.variables)
            if (!happening.effects.writes(variable))
                variables.push_back(::tyr::planning::VariableEntry { variable, ::tyr::planning::FrontierRole::InvariantEnd, now });
        regroup();
    }

    /// Records the numeric over-all reads of a start at `now` as readers (the end reads them again); its open action
    /// protects its FDR ones (Timeline's open_action).
    void protect(const ::tyr::planning::Happening& happening, ::tyr::planning::Timepoint now)
    {
        for (const auto term : happening.over_all.terms)
            terms.push_back(::tyr::planning::TermEntry { term, ::tyr::planning::FrontierRole::Reader, now });
        regroup();
    }

    /// Orders its entries canonically before their timepoints are renumbered: by variable (or term) and role, then by the
    /// timepoint's window in the network (`windows`, by timepoint).
    void sort(std::span<const ::tyr::formalism::Interval> windows)
    {
        const auto window = [&](::tyr::planning::Timepoint timepoint) { return windows[timepoint.value]; };
        std::ranges::sort(variables,
                          [&](const ::tyr::planning::VariableEntry& a, const ::tyr::planning::VariableEntry& b)
                          { return std::tuple(a.variable, a.role, window(a.timepoint)) < std::tuple(b.variable, b.role, window(b.timepoint)); });
        std::ranges::sort(terms,
                          [&](const ::tyr::planning::TermEntry& a, const ::tyr::planning::TermEntry& b)
                          { return std::tuple(a.term, a.role, window(a.timepoint)) < std::tuple(b.term, b.role, window(b.timepoint)); });
        std::ranges::sort(every_readers, [&](::tyr::planning::Timepoint a, ::tyr::planning::Timepoint b) { return window(a) < window(b); });
    }

    /// Renumbers each timepoint it keeps by `kept` (planning::keep: in their order; interning sorts them and drops
    /// duplicates: the record's fields are sets). Role by role, writers first: a variable has one writer, so the writers
    /// number their timepoints without ties, whatever the variables' numbering (a ground task's or a lifted one's).
    void renumber(::tyr::planning::KeptTimepoints& kept)
    {
        using ::tyr::planning::FrontierRole;
        for (const auto role : { FrontierRole::Writer, FrontierRole::Reader, FrontierRole::InvariantEnd })
            for (auto& entry : variables)
                if (entry.role == role)
                    entry.timepoint = ::tyr::planning::keep(kept, entry.timepoint);
        for (const auto role : { FrontierRole::Writer, FrontierRole::Reader })
            for (auto& entry : terms)
                if (entry.role == role)
                    entry.timepoint = ::tyr::planning::keep(kept, entry.timepoint);
        for (auto& timepoint : every_readers)
            timepoint = ::tyr::planning::keep(kept, timepoint);
    }

    static constexpr auto fields() noexcept
    {
        return urd::Fields<urd::field<"variables", &builder::variables>,
                           urd::field<"terms", &builder::terms>,
                           urd::field<"every_readers", &builder::every_readers>> {};
    }

    static constexpr auto functions() noexcept
    {
        return urd::Functions<urd::function<"record", &builder::record, urd::arg<"happening">, urd::arg<"now">>,
                              urd::function<"protect", &builder::protect, urd::arg<"happening">, urd::arg<"now">>,
                              urd::function<"end_invariants", &builder::end_invariants, urd::arg<"happening">, urd::arg<"now">>,
                              urd::function<"sort", &builder::sort, urd::arg<"windows">>,
                              urd::function<"renumber", &builder::renumber, urd::arg<"kept">>> {};
    }

private:
    /// Its entries grouped by variable (and by term) again, after it appended some.
    void regroup()
    {
        std::ranges::sort(variables);
        std::ranges::sort(terms);
    }
};

}  // namespace urd

#endif
