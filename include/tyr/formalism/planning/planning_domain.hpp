// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_FORMALISM_PLANNING_PLANNING_DOMAIN_HPP_
#define TYR_FORMALISM_PLANNING_PLANNING_DOMAIN_HPP_

#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/domain_view.hpp"

#include <filesystem>
#include <fmt/base.h>
#include <optional>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace tyr::formalism
{

class PlanningDomain
{
public:
    PlanningDomain(DomainView domain, RepositoryPtr repository, std::optional<std::filesystem::path> path = std::nullopt) :
        m_repository(std::move(repository)),
        m_domain(domain),
        m_path(std::move(path))
    {
        if (&m_domain.context() != m_repository.get())
            throw std::invalid_argument("Domain context does not match the given Repository.");
    }

    [[nodiscard]] auto domain() const noexcept { return m_domain; }

    [[nodiscard]] const auto& repository() const noexcept { return m_repository; }

    [[nodiscard]] const auto& path() const noexcept { return m_path; }

private:
    RepositoryPtr m_repository;
    DomainView m_domain;
    std::optional<std::filesystem::path> m_path;
};

/// A parsed domain is serialized as its domain and the path it was read from (pyyggdrasil.serialization).
template<class Archive>
void describe_fields(Archive& ar, std::type_identity<PlanningDomain> /*type*/)
{
    ar.field("domain", [](const auto& value) -> decltype(auto) { return (value.domain()); });
    ar.field("path", [](const auto& value) -> decltype(auto) { return (value.path()); });
}

}

/// A planning domain: its domain.
template<>
struct fmt::formatter<tyr::formalism::PlanningDomain> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::formalism::PlanningDomain& value, fmt::format_context& context) const;
};

#endif
