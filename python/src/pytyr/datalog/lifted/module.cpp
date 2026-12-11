// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "module.hpp"

#include "../datalog.hpp"
#include "pytyr/module.hpp"

namespace tyr::datalog
{

void bind_lifted_module_definitions(nb::module_& m)
{
    using namespace nb::literals;
    using ProgramT = Program<LiftedTag>;
    using ConstWorkspace = ConstProgramWorkspace<LiftedTag>;

    bind_task_policies<LiftedTag>(m);

    bind_task_facts<LiftedTag>(m);
    nb::class_<ConstWorkspace>(m, "ConstProgramWorkspace").def_ro("facts", &ConstWorkspace::facts);

    nb::class_<ProgramT>(m, "Program")
        .def(nb::init<formalism::ProgramView<LiftedTag>, formalism::RepositoryPtr>(), "program"_a, "repository"_a)
        .def("program", &ProgramT::program)
        .def("program_repository", nb::overload_cast<>(&ProgramT::program_repository, nb::const_), nb::rv_policy::reference_internal)
        .def("const_program_workspace", &ProgramT::const_program_workspace, nb::rv_policy::reference_internal);

    bind_common_configurations<LiftedTag>(m);
}

}
