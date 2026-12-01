// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The repository's symbol keys 21..41 and its builder's types (their checkouts, scratch records and interning) 24..47 (src/formalism/repository.cpp).

#include "tyr/formalism/interning.hpp"
#include "tyr/formalism/repository.hpp"

#include <yggdrasil/formalism/builder_instantiations.hpp>
#include <yggdrasil/formalism/built_insert_instantiations.hpp>
#include <yggdrasil/formalism/repository_impl.hpp>
#include <yggdrasil/formalism/repository_instantiations.hpp>

YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 31, 62)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 34, 68)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 34, 68)
