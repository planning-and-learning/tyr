// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

// The repository's symbol keys 0..20 and its builder's types (their checkouts, scratch records and interning) 0..23 (src/formalism/repository.cpp).

#include "tyr/formalism/detail/built_insert_instantiations.hpp"
#include "tyr/formalism/interning.hpp"
#include "tyr/formalism/repository.hpp"

#include <yggdrasil/formalism/builder_instantiations.hpp>
#include <yggdrasil/formalism/built_insert_instantiations.hpp>
#include <yggdrasil/formalism/repository_impl.hpp>
#include <yggdrasil/formalism/repository_instantiations.hpp>

YGG_FORMALISM_PART_KEYS(, tyr::formalism::Repository, 0, 0, 31)
YGG_FORMALISM_BUILDER_TYPES(, tyr::formalism::Builder, 0, 34)
YGG_FORMALISM_BUILT_INSERTS(, tyr::formalism::Builder, 0, 34)
// Interning a lifted action binding being built (a transition label's): here, the lightest of the four sources.
TYR_FORMALISM_BINDING_VIEW_INSERT()
