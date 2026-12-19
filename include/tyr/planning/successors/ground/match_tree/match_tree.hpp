// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_MATCH_TREE_HPP_
#define TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_MATCH_TREE_HPP_

#include "tyr/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/successors/ground/match_tree/declarations.hpp"
#include "tyr/planning/successors/ground/match_tree/repository.hpp"

#include <boost/compat/function_ref.hpp>
#include <memory>
#include <optional>
#include <urd/elements/view.hpp>
#include <urd/kinds.hpp>
#include <urd/repr/queues/queue.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/store.hpp>
#include <urd/tags.hpp>
#include <utility>
#include <yggdrasil/core/buffers.hpp>
#include <yggdrasil/core/config.hpp>

namespace tyr::planning::match_tree
{

template<typename Tag>
class MatchTree
{
private:
    using NodeBuilderView = urd::resolved_t<Node<Tag>, Repository<Tag>>;

    struct Definition
    {
        explicit Definition(std::shared_ptr<const formalism::Repository> context) : repository(static_cast<ygg::uint_t>(0), std::move(context)) {}

        Repository<Tag> repository;  // Constant index 0 is sufficient because match-tree node views are never compared.
        std::optional<Node<Tag>> root;
    };

    /// The nodes a generation has still to visit.
    using Stack = urd::Store<urd::queue<NodeBuilderView>, urd::lifo>;

    explicit MatchTree(std::shared_ptr<const Definition> definition);

    std::shared_ptr<const Definition> m_definition;
    /// A stack drawn per generation: one nested in a callback has its own.
    ygg::Buffers<Stack> m_stacks;

public:
    MatchTree(urd::Store<urd::sequence<urd::index_view<Tag, formalism::Repository>>> elements, std::shared_ptr<const formalism::Repository> context);
    ~MatchTree();

    static MatchTreePtr<Tag> create(urd::Store<urd::sequence<urd::index_view<Tag, formalism::Repository>>> elements,
                                    std::shared_ptr<const formalism::Repository> context);

    [[nodiscard]] MatchTreePtr<Tag> make_worker() const;

    MatchTree(const MatchTree& other) = delete;
    MatchTree& operator=(const MatchTree& other) = delete;
    MatchTree(MatchTree&& other) = delete;
    MatchTree& operator=(MatchTree&& other) = delete;

    /// Calls `callback` with each element applicable in `state`, which returns false to stop. Whether none stopped.
    bool generate(const StateContext<GroundTag>& state, boost::compat::function_ref<bool(urd::index_view<Tag, formalism::Repository>)> callback);
};

}

#endif
