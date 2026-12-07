// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_DECLARATIONS_HPP_
#define TYR_PLANNING_SUCCESSORS_GROUND_MATCH_TREE_DECLARATIONS_HPP_

#include "tyr/formalism/declarations.hpp"

#include <boost/mp11.hpp>
#include <concepts>
#include <string_view>
#include <urd/elements/concepts.hpp>
#include <urd/elements/out_of_line.hpp>
#include <variant>
#include <vector>

namespace tyr::planning::match_tree
{
/**
 * Nodes
 */

template<typename Tag>
struct AtomSelectorNode
{
    static constexpr std::string_view name = urd::joined_name<"AtomSelectorNode", Tag::name>;
    using storage = urd::interned;
};

template<typename Tag>
struct VariableSelectorNode
{
    static constexpr std::string_view name = urd::joined_name<"VariableSelectorNode", Tag::name>;
    using storage = urd::interned;
};

template<typename Tag>
struct NegativeFactSelectorNode
{
    static constexpr std::string_view name = urd::joined_name<"NegativeFactSelectorNode", Tag::name>;
    using storage = urd::interned;
};

template<typename Tag>
struct NumericConstraintSelectorNode
{
    static constexpr std::string_view name = urd::joined_name<"NumericConstraintSelectorNode", Tag::name>;
    using storage = urd::interned;
};

template<typename Tag>
struct ElementGeneratorNode
{
    static constexpr std::string_view name = urd::joined_name<"ElementGeneratorNode", Tag::name>;
    using storage = urd::interned;
};

/// The node kinds of a match tree, in the order of the Node variant.
template<typename Tag>
using NodeTypes = boost::mp11::
    mp_list<AtomSelectorNode<Tag>, NumericConstraintSelectorNode<Tag>, VariableSelectorNode<Tag>, NegativeFactSelectorNode<Tag>, ElementGeneratorNode<Tag>>;

/// A match-tree node: one of the node kinds (NodeTypes, in that order). Stored as it is, not interned; read through a
/// Repository<Tag> (urd::resolve) as the std::variant of the kinds' views.
template<typename Tag>
using Node = urd::index_variant<NodeTypes<Tag>>;

template<typename Tag>
using RepositoryTypes = NodeTypes<Tag>;

/**
 * MatchTree
 */

template<typename Tag>
class MatchTree;
template<typename Tag>
using MatchTreePtr = std::unique_ptr<MatchTree<Tag>>;

/**
 * Aliases
 */

template<typename Tag>
class Repository;
template<typename Tag>
using RepositoryPtr = std::unique_ptr<Repository<Tag>>;

}

/// The repository's builders, of its kinds, are written (as are their views), compared and hashed out of line, in
/// src/planning/formatter.cpp: a source writing or comparing a record calls them instead of compiling them for every record
/// below it (urd/elements/out_of_line.hpp).
template<typename Tag>
struct urd::out_of_line<tyr::planning::match_tree::Repository<Tag>>
{
    using kinds = tyr::planning::match_tree::RepositoryTypes<Tag>;
};

#endif
