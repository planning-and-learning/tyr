// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "module.hpp"

#include "datalog.hpp"
#include "ground/module.hpp"
#include "lifted/module.hpp"
#include "pytyr/module.hpp"

#include <urd/python/bindings.hpp>
#include <vefr/kckp/kckp.hpp>

namespace tyr::datalog
{

void bind_module_definitions(nb::module_& m)
{
    bind_fact_sets(m);
    bind_annotations(m);
    bind_policies(m);
    urd::python::bind_data<vefr::kckp::Vertex>(m);

    nb::class_<ProgramStatistics>(m, "ProgramStatistics")
        .def(nb::init<>())
        .def_rw("num_executions", &ProgramStatistics::num_executions)
        .def_rw("parallel_time", &ProgramStatistics::parallel_time)
        .def_rw("total_time", &ProgramStatistics::total_time);

    nb::class_<GroundQueueStatistics>(m, "GroundQueueStatistics")
        .def(nb::init<>())
        .def_rw("num_rules_fired", &GroundQueueStatistics::num_rules_fired)
        .def_rw("num_facts_derived", &GroundQueueStatistics::num_facts_derived);

    auto ground_module = m.def_submodule("ground", "Evaluation of ground Datalog programs.");
    bind_ground_module_definitions(ground_module);

    auto lifted_module = m.def_submodule("lifted", "Evaluation of lifted Datalog programs.");
    bind_lifted_module_definitions(lifted_module);
}

}
