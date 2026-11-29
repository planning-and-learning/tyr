// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The builder's construction and destruction, which touch the storages of all its types (src/formalism/repository.cpp).

#include "tyr/formalism/interning.hpp"
#include "tyr/formalism/repository.hpp"

#include <yggdrasil/formalism/builder_instantiations.hpp>
#include <yggdrasil/formalism/repository_impl.hpp>
#include <yggdrasil/formalism/repository_instantiations.hpp>

YGG_FORMALISM_BUILDER_MEMBERS(, tyr::formalism::Builder)
