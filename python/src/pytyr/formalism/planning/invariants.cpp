// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "bindings.hpp"
#include "pytyr/module.hpp"
#include "tyr/formalism/planning/formatter.hpp"
#include "tyr/formalism/planning/invariants/matcher.hpp"
#include "tyr/formalism/planning/invariants/mutexes.hpp"
#include "tyr/formalism/planning/invariants/ordering.hpp"
#include "tyr/formalism/planning/invariants/synthesis.hpp"
#include "tyr/formalism/planning/planning_domain.hpp"
#include "tyr/formalism/repository.hpp"

#include <nanobind/stl/optional.h>
#include <nanobind/stl/pair.h>
#include <nanobind/stl/vector.h>
#include <urd/format.hpp>
#include <urd/python/sequences/sequence.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <yggdrasil/python/bindings.hpp>

namespace tyr::formalism::invariant
{

namespace
{
template<typename T>
void bind_substitution_function(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using V = unification::SubstitutionFunction<T>;

    auto cls = nb::class_<V>(m, name.c_str())
                   .def(nb::init<>())
                   .def(nb::init<urd::Store<urd::sequence<ParameterPosition>>>(), "parameters"_a)
                   .def_static("from_range", &V::from_range, "offset"_a, "size"_a)
                   .def("size", &V::size)
                   .def_prop_ro("parameters",
                                [](const V& self)
                                {
                                    const auto parameters = self.parameters();
                                    return urd::Store<urd::sequence<ParameterPosition>>(parameters.begin(), parameters.end());
                                })
                   .def("contains_parameter", &V::contains_parameter, "parameter"_a)
                   .def("is_bound", &V::is_bound, "parameter"_a)
                   .def("is_unbound", &V::is_unbound, "parameter"_a)
                   .def("has_binding", &V::is_bound, "parameter"_a)
                   .def(
                       "get",
                       [](const V& self, ParameterPosition p) -> std::optional<T>
                       {
                           const auto* slot = self.try_get(p);
                           if (slot == nullptr)
                               throw nb::key_error("parameter not in substitution domain");
                           return *slot;
                       },
                       "parameter"_a)
                   .def(
                       "set",
                       [](V& self, ParameterPosition p, std::optional<T> value)
                       {
                           auto* slot = self.try_get(p);
                           if (slot == nullptr)
                               throw nb::key_error("parameter not in substitution domain");
                           *slot = std::move(value);
                       },
                       "parameter"_a,
                       "value"_a)
                   .def(
                       "assign",
                       [](V& self, ParameterPosition p, const T& value)
                       {
                           if (!self.contains_parameter(p))
                               throw nb::key_error("parameter not in substitution domain");
                           return self.assign(p, value);
                       },
                       "parameter"_a,
                       "value"_a)
                   .def(
                       "assign_or_check",
                       [](V& self, ParameterPosition p, const T& value)
                       {
                           if (!self.contains_parameter(p))
                               throw nb::key_error("parameter not in substitution domain");
                           return self.assign_or_check(p, value);
                       },
                       "parameter"_a,
                       "value"_a)
                   .def(
                       "clear",
                       [](V& self, ParameterPosition p)
                       {
                           auto* slot = self.try_get(p);
                           if (slot == nullptr)
                               throw nb::key_error("parameter not in substitution domain");
                           *slot = std::nullopt;
                       },
                       "parameter"_a)
                   .def("reset", &V::reset)
                   .def("items",
                        [](const V& self)
                        {
                            urd::Store<urd::sequence<std::pair<ParameterPosition, T>>> result;
                            self.for_each_binding([&](ParameterPosition p, const T& value) { result.emplace_back(p, value); });
                            return result;
                        })
                   .def("__contains__", [](const V& self, ParameterPosition p) { return self.contains_parameter(p); }, "parameter"_a);
    ygg::add_print(cls);
    urd::python::add_comparison(cls);
    urd::python::add_hash(cls);
}

void bind_mutex_group(nb::module_& m, const std::string& name)
{
    using V = MutexGroup;

    nb::class_<V>(m, name.c_str()).def_ro("invariant", &V::invariant).def_ro("objects", &V::objects).def_ro("atoms", &V::atoms);
}

void bind_invariant_match_data(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using V = InvariantMatchData;
    using ObjectSubstitution = unification::SubstitutionFunction<urd::index<Object>>;

    nb::class_<V>(m, name.c_str())
        .def(nb::init<InvariantView, urd::Store<urd::sequence<ObjectSubstitution>>>(), "invariant"_a, "rigid_variable_bindings"_a)
        .def_prop_ro("invariant", &V::invariant)
        .def_prop_ro("rigid_variable_bindings", &V::rigid_variable_bindings);
}

void bind_query_workspace(nb::module_& m, const std::string& name)
{
    using V = QueryWorkspace;

    nb::class_<V>(m, name.c_str())  //
        .def(nb::init<>());
}

void bind_query_result_match(nb::module_& m, const std::string& name)
{
    using V = QueryResult::Match;

    nb::class_<V>(m, name.c_str())  //
        .def_ro("invariant_index", &V::invariant_index)
        .def_ro("binding_index", &V::binding_index);
}

void bind_query_result(nb::module_& m, const std::string& name)
{
    using V = QueryResult;

    nb::class_<V>(m, name.c_str())  //
        .def(nb::init<>())
        .def_rw("matches", &V::matches);
}

void bind_matcher(nb::module_& m, const std::string& name)
{
    using namespace nb::literals;
    using V = Matcher;
    using MatchDataList = InvariantMatchDataList;

    nb::class_<V>(m, name.c_str())
        .def(nb::init<MatchDataList>(), "invariant_match_data"_a)
        .def("query",
             nb::overload_cast<AtomView<GroundTag, FluentTag>, QueryResult&, QueryWorkspace&>(&V::query, nb::const_),
             "atom"_a,
             "result"_a,
             "workspace"_a)
        .def("query", nb::overload_cast<AtomView<GroundTag, FluentTag>>(&V::query, nb::const_), "atom"_a);
}
}

/**
 * bind_invariants
 */

void bind_invariants(nb::module_& m)
{
    using namespace nb::literals;
    bind_mutex_group(m, "MutexGroup");
    bind_substitution_function<urd::index<Object>>(m, "ObjectSubstitution");
    bind_substitution_function<Term>(m, "TermSubstitution");
    bind_invariant_match_data(m, "InvariantMatchData");
    bind_query_workspace(m, "InvariantQueryWorkspace");
    bind_query_result_match(m, "InvariantQueryResultMatch");
    bind_query_result(m, "InvariantQueryResult");
    bind_matcher(m, "InvariantMatcher");

    m.def(
        "synthesize_invariants",
        [](const PlanningDomain& domain) { return invariant::synthesize_invariants(domain.domain(), *domain.repository()); },
        "domain"_a,
        "The domain's invariants, interned into its repository, which must outlive them. Call it before parsing tasks of the "
        "domain: a repository must not change once tasks branch from it; later calls only find the interned invariants.");
    nb::enum_<invariant::InvariantOrderCriterion>(m, "InvariantOrderCriterion")
        .value("MinStolenPredicates", invariant::InvariantOrderCriterion::MinStolenPredicates)
        .value("MaxResidualAtoms", invariant::InvariantOrderCriterion::MaxResidualAtoms)
        .value("Lexicographic", invariant::InvariantOrderCriterion::Lexicographic)
        .value("Random", invariant::InvariantOrderCriterion::Random);
    nb::class_<invariant::InvariantOrderOptions>(m, "InvariantOrderOptions")
        .def(nb::init<>())
        .def(
            "__init__",
            [](invariant::InvariantOrderOptions* self, urd::Store<urd::sequence<invariant::InvariantOrderCriterion>> criteria, std::uint64_t random_seed)
            { new (self) invariant::InvariantOrderOptions { std::move(criteria), random_seed }; },
            "criteria"_a,
            "random_seed"_a = 0)
        .def_rw("criteria", &invariant::InvariantOrderOptions::criteria)
        .def_rw("random_seed", &invariant::InvariantOrderOptions::random_seed);
    // Two overloads instead of a default InvariantOrderOptions object, which nanobind would keep for the module's lifetime.
    m.def("compute_invariant_order_greedy", &invariant::compute_invariant_order_greedy, "invariants"_a, "options"_a);
    m.def(
        "compute_invariant_order_greedy",
        [](const InvariantViewList& invariants) { return invariant::compute_invariant_order_greedy(invariants); },
        "invariants"_a);
    m.def("compute_mutex_groups", &invariant::compute_mutex_groups, "initial_atoms"_a, "all_atoms"_a, "invariants"_a);
    m.def("compute_mutex_groups_in_order", &invariant::compute_mutex_groups_in_order, "initial_atoms"_a, "all_atoms"_a, "invariant_order"_a);
    m.def("compute_all_mutex_groups", &invariant::compute_all_mutex_groups, "initial_atoms"_a, "all_atoms"_a, "invariants"_a);
}
}
