// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_STATES_STATIC_STATE_HPP_
#define TYR_PLANNING_STATES_STATIC_STATE_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/atom_view.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/function_term_view.hpp"
#include "tyr/formalism/planning/declarations.hpp"

#include <functional>
#include <limits>
#include <ranges>
#include <urd/elements/index.hpp>
#include <urd/elements/view.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/maps/index_map.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/values/dense_set.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning
{

class StaticState
{
public:
    StaticState(formalism::AtomListView<GroundTag, formalism::StaticTag> atoms,
                formalism::FunctionTermValueListView<GroundTag, formalism::StaticTag> fterm_values);

    template<TaskKind Kind>
    explicit StaticState(formalism::TaskView<Kind> task);

    [[nodiscard]] bool test(urd::index<formalism::Atom<GroundTag, formalism::StaticTag>> index) const { return m_atoms.contains(index); }

    [[nodiscard]] ygg::float_t get(urd::index<formalism::FunctionTerm<GroundTag, formalism::StaticTag>> index) const noexcept
    { return m_numeric_variables.visit(index, std::identity {}, std::numeric_limits<ygg::float_t>::quiet_NaN()); }

    [[nodiscard]] bool test(formalism::AtomView<GroundTag, formalism::StaticTag> atom) const { return test(atom.index()); }

    [[nodiscard]] ygg::float_t get(formalism::FunctionTermView<GroundTag, formalism::StaticTag> fterm) const noexcept { return get(fterm.index()); }

    /// In ascending order.
    [[nodiscard]] auto atoms() const noexcept { return std::views::all(m_atoms); }

    [[nodiscard]] auto fterm_index_values() const noexcept
    {
        return urd::transform(m_numeric_variables, [](const auto& entry) { return std::pair(entry.first, entry.second); });
    }

private:
    urd::Store<urd::set<urd::index<formalism::Atom<GroundTag, formalism::StaticTag>>>, urd::dense, urd::sorted> m_atoms;
    urd::Store<urd::map<urd::index<formalism::FunctionTerm<GroundTag, formalism::StaticTag>>, ygg::float_t>, urd::dense> m_numeric_variables;
};

}

#endif
