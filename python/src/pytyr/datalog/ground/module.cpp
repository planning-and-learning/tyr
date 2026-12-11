// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "module.hpp"

#include "../datalog.hpp"
#include "pytyr/module.hpp"

namespace tyr::datalog
{

void bind_ground_module_definitions(nb::module_& m)
{
    using namespace nb::literals;
    using ProgramT = Program<GroundTag>;
    using ConstWorkspace = ConstProgramWorkspace<GroundTag>;

    bind_task_policies<GroundTag>(m);

    bind_task_facts<GroundTag>(m);
    nb::class_<ConstWorkspace>(m, "ConstProgramWorkspace").def_ro("program", &ConstWorkspace::program).def_ro("facts", &ConstWorkspace::facts);

    nb::class_<ProgramT>(m, "Program")
        .def(nb::init<formalism::ProgramView<GroundTag>, formalism::RepositoryPtr>(), "program"_a, "repository"_a)
        .def("program", &ProgramT::program)
        .def("program_repository", nb::overload_cast<>(&ProgramT::program_repository), nb::rv_policy::reference_internal)
        .def("const_program_workspace", &ProgramT::const_program_workspace, nb::rv_policy::reference_internal);

    bind_common_configurations<GroundTag>(m);
}

}
