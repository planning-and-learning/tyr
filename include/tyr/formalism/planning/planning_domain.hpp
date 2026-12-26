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
#include <utility>
#include <yggdrasil/formatting/without_format_spec.hpp>

namespace ygg::serialization
{
class Dictionaries;
}

namespace tyr::formalism
{

/// A parsed domain: the view of its content, which keeps the repository it is read through alive.
class PlanningDomain : public DomainView
{
public:
    PlanningDomain(DomainView domain, RepositoryPtr repository, std::optional<std::filesystem::path> path = std::nullopt) :
        DomainView(domain),
        m_repository(std::move(repository)),
        m_path(std::move(path))
    {
        if (&context() != m_repository.get())
            throw std::invalid_argument("Domain context does not match the given Repository.");
    }

    /// The domain's content alone, without what keeps it alive.
    [[nodiscard]] const DomainView& view() const noexcept { return *this; }

    [[nodiscard]] const auto& repository() const noexcept { return m_repository; }

    [[nodiscard]] const auto& path() const noexcept { return m_path; }

private:
    RepositoryPtr m_repository;
    std::optional<std::filesystem::path> m_path;
};

/// A parsed domain is serialized as its content (pyyggdrasil.serialization).
inline const DomainView& serialize_as(ygg::serialization::Dictionaries& /*dictionaries*/, const PlanningDomain& domain) { return domain; }

}

/// A planning domain: its domain.
template<>
struct fmt::formatter<tyr::formalism::PlanningDomain> : ygg::without_format_spec
{
    fmt::format_context::iterator format(const tyr::formalism::PlanningDomain& value, fmt::format_context& context) const;
};

#endif
