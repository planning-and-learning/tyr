/*
 * Copyright (C) 2025-2026 Dominik Drexler
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <https://www.gnu.org/licenses/>.
 */

#include "pytyr/planning/lifted/deterministic/astar_eager/module.hpp"

#include "pytyr/module.hpp"
#include "pytyr/planning/environments/deterministic/algorithms/astar_eager.hpp"

namespace tyr::planning::astar_eager
{

void bind_lifted_module_definitions(nb::module_& m) { bind_module_definitions_impl<LiftedTag>(m); }

}  // namespace tyr::planning::astar_eager
