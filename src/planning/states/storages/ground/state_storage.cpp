// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "tyr/formalism/planning/task_view.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/states/storages/ground/fact_storage_builder.hpp"
#include "tyr/planning/tasks/ground/task.hpp"

#include <urd/bits.hpp>

namespace tyr::planning
{

StateLayout<GroundTag>::StateLayout(const Task<GroundTag>& task)
{
    constexpr auto bits_per_block = static_cast<ygg::uint_t>(urd::bits::bits_per_block_v<ygg::uint_t>);

    auto current_bit = ygg::uint_t { 0 };
    for (const auto variable : task.formalism_task().task().fluent_variables())
    {
        const auto domain_size = static_cast<ygg::uint_t>(variable.atoms().size() + 1);
        const auto length = static_cast<ygg::uint_t>(urd::bits::bits_needed(domain_size));

        fluent_infos.push_back(VariableInfo {
            .begin = current_bit / bits_per_block,
            .offset = static_cast<uint8_t>(current_bit % bits_per_block),
            .length = static_cast<uint8_t>(length),
        });

        current_bit += length;
    }

    fluent_num_blocks = urd::bits::ceil_div(current_bit, bits_per_block);
    derived_num_bits = static_cast<ygg::uint_t>(task.formalism_task().task().atoms(formalism::DerivedTag {}).size());
}

}
