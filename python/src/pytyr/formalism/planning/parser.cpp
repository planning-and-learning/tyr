// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/planning/parser.hpp"

#include "bindings.hpp"
#include "pytyr/module.hpp"

#include <loki/loki.hpp>
#include <nanobind/stl/filesystem.h>
#include <nanobind/stl/optional.h>
#include <nanobind/stl/string.h>

namespace tyr::formalism
{

void bind_parser(nb::module_& m)
{
    using namespace nb::literals;
    nb::class_<Parser>(m, "Parser")
        .def(nb::init<const std::filesystem::path&, const loki::semantic::ParserOptions&>(),
             "domain_filepath"_a,
             "parser_options"_a = loki::semantic::ParserOptions())
        .def(nb::init<const std::string&, std::optional<std::filesystem::path>, const loki::semantic::ParserOptions&>(),
             "domain_description"_a,
             "domain_filepath"_a,
             "parser_options"_a = loki::semantic::ParserOptions())
        .def("parse_task",
             nb::overload_cast<const std::filesystem::path&, const loki::semantic::ParserOptions&>(&Parser::parse_task),
             "task_filepath"_a,
             "parser_options"_a = loki::semantic::ParserOptions())
        .def("parse_task",
             nb::overload_cast<const std::string&, std::optional<std::filesystem::path>, const loki::semantic::ParserOptions&>(&Parser::parse_task),
             "task_description"_a,
             "task_filepath"_a,
             "parser_options"_a = loki::semantic::ParserOptions())
        .def("formalism_domain", &Parser::formalism_domain);
}

}
