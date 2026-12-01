// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "planning/environments/deterministic/successors/successor_compositions.hpp"
#include "planning/parser.hpp"
#include "tyr/formalism/datalog/declarations.hpp"
#include "tyr/formalism/declarations.hpp"
#include "tyr/formalism/planning/declarations.hpp"
#include "tyr/formalism/planning/fdr_value.hpp"
#include "tyr/formalism/planning/parser.hpp"
#include "tyr/formalism/repository.hpp"
#include "tyr/planning/axioms/axiom_evaluator.hpp"
#include "tyr/planning/declarations.hpp"
#include "tyr/planning/environments/deterministic/nodes/labeled_node_view.hpp"
#include "tyr/planning/environments/deterministic/plans/plan_view.hpp"
#include "tyr/planning/environments/successors/successors.hpp"
#include "tyr/planning/nodes/node_concepts.hpp"
#include "tyr/planning/nodes/node_view.hpp"
#include "tyr/planning/programs/rpg.hpp"
#include "tyr/planning/states/state_builder.hpp"
#include "tyr/planning/states/state_data.hpp"
#include "tyr/planning/states/state_delta.hpp"
#include "tyr/planning/states/state_repository.hpp"
#include "tyr/planning/states/state_view.hpp"
#include "tyr/planning/states/state_view_concepts.hpp"
#include "tyr/planning/states/storages/atom_storage_view.hpp"
#include "tyr/planning/states/storages/fact_storage_view.hpp"
#include "tyr/planning/states/storages/numeric_storage_view.hpp"
#include "tyr/planning/states/storages/policies/policy.hpp"
#include "tyr/planning/successors/ground/successor_generator.hpp"
#include "tyr/planning/successors/lifted/successor_generator.hpp"
#include "tyr/planning/tasks/ground/task.hpp"
#include "tyr/planning/tasks/lifted/task.hpp"

#include <algorithm>
#include <barrier>
#include <cmath>
#include <concepts>
#include <filesystem>
#include <future>
#include <gtest/gtest.h>
#include <limits>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <urd/elements/builder.hpp>
#include <urd/elements/children.hpp>
#include <urd/elements/clone.hpp>
#include <urd/elements/handle.hpp>
#include <urd/elements/hash.hpp>
#include <urd/repr/sequences/segmented.hpp>
#include <urd/repr/sequences/sequence.hpp>
#include <urd/repr/slots/slots.hpp>
#include <urd/store.hpp>
#include <utility>
#include <yggdrasil/execution/onetbb.hpp>

template<typename Kind>
concept StateIndexContract =
    std::constructible_from<urd::index<tyr::planning::State<Kind>>, ygg::uint_t> && std::totally_ordered<urd::index<tyr::planning::State<Kind>>>;

namespace
{
template<typename State>
class StateWithoutMetadata : public State
{
public:
    explicit StateWithoutMetadata(State state) : State(std::move(state)) {}

private:
    using KindType = void;
    using TaskType = void;
};

template<tyr::planning::IterableViewStateConcept State>
struct StateFormattingView
{
    const State* state;

    template<tyr::formalism::FactKind F>
    [[nodiscard]] auto atoms() const
    { return state->template atoms<F>(); }

    [[nodiscard]] auto fluent_facts() const { return state->fluent_facts(); }

    template<tyr::formalism::FactKind F>
    [[nodiscard]] auto fterm_values() const
    { return state->template fterm_values<F>(); }
};

struct StateWithMutableAtoms : StateWithoutMetadata<tyr::planning::SharedStateBuilderView<tyr::GroundTag>>
{
    template<tyr::formalism::FactKind F>
    auto atom_indices()
    { return tyr::planning::SharedStateBuilderView<tyr::GroundTag>::atom_indices<F>(); }
};

}  // namespace

using StateKinds = boost::mp11::mp_list<tyr::GroundTag, tyr::LiftedTag>;
static_assert([]<typename... Kinds>(boost::mp11::mp_list<Kinds...>) { return (StateIndexContract<Kinds> && ...); }(StateKinds {}));
static_assert([]<typename... Kinds>(boost::mp11::mp_list<Kinds...>) { return (std::totally_ordered<tyr::planning::StateView<Kinds>> && ...); }(StateKinds {}));
static_assert(
    []<typename... Kinds>(boost::mp11::mp_list<Kinds...>)
    {
        return ((tyr::planning::StateBuilderViewConcept<tyr::planning::SharedStateBuilderView<Kinds>, Kinds>
                 && tyr::planning::StateBuilderViewConcept<tyr::planning::StateBuilderView<Kinds>, Kinds>
                 && tyr::planning::StateBuilderViewConcept<tyr::planning::SharedStateBuilderView<Kinds>&, Kinds>
                 && tyr::planning::StateBuilderViewConcept<const tyr::planning::StateBuilderView<Kinds>&, Kinds>
                 && tyr::planning::StateBuilderViewConcept<tyr::planning::SharedStateBuilderView<Kinds>&&, Kinds>
                 && tyr::planning::StateBuilderViewConcept<tyr::planning::StateBuilderView<Kinds>&, Kinds>
                 && tyr::planning::StateBuilderViewConcept<const tyr::planning::StateBuilderView<Kinds>&, Kinds>
                 && tyr::planning::StateBuilderViewConcept<tyr::planning::StateBuilderView<Kinds>&&, Kinds>
                 && !tyr::planning::StateBuilderViewConcept<volatile tyr::planning::SharedStateBuilderView<Kinds>&, Kinds>
                 && !tyr::planning::StateBuilderViewConcept<volatile tyr::planning::StateBuilderView<Kinds>&, Kinds>)
                && ...);
    }(StateKinds {}));

template<typename T>
concept HasStateIdentity = requires(const T& state) { state.index(); } || requires(const T& state) { state.pack(); };

static_assert(
    []<typename... Kinds>(boost::mp11::mp_list<Kinds...>)
    {
        return ((HasStateIdentity<tyr::planning::StateBuilderView<Kinds>>
                 && !tyr::planning::StateBuilderViewConcept<urd::builder<tyr::planning::State<Kinds>, tyr::planning::StateRepository<Kinds>>, Kinds>)
                && ...);
    }(StateKinds {}));
static_assert(!tyr::planning::StateBuilderViewConcept<int, tyr::GroundTag>);
static_assert(!tyr::planning::StateBuilderViewConcept<const int&, tyr::GroundTag>);
static_assert(tyr::planning::StateBuilderViewConcept<tyr::planning::StateBuilderView<tyr::GroundTag>, tyr::GroundTag>);
static_assert(tyr::planning::StateBuilderViewConcept<tyr::planning::SharedStateBuilderView<tyr::LiftedTag>, tyr::LiftedTag>);
static_assert(!tyr::planning::StateBuilderViewConcept<tyr::planning::StateBuilderView<tyr::GroundTag>, tyr::LiftedTag>);
static_assert(!tyr::planning::StateBuilderViewConcept<tyr::planning::SharedStateBuilderView<tyr::LiftedTag>, tyr::GroundTag>);
static_assert(!tyr::planning::StateBuilderViewConcept<const tyr::planning::StateBuilderView<tyr::GroundTag>&, tyr::LiftedTag>);
static_assert(!tyr::planning::StateBuilderViewConcept<const tyr::planning::SharedStateBuilderView<tyr::LiftedTag>&, tyr::GroundTag>);

static_assert(!tyr::planning::StateBuilderViewConcept<tyr::planning::SharedStateBuilderView<tyr::GroundTag>, void>);
static_assert(!tyr::planning::StateBuilderViewConcept<tyr::planning::SharedStateBuilderView<tyr::GroundTag>, int>);
static_assert(!tyr::planning::IterableStateConcept<StateWithMutableAtoms&>);
static_assert(
    []<typename... Kinds>(boost::mp11::mp_list<Kinds...>)
    {
        return ((tyr::planning::StateBuilderViewConcept<StateWithoutMetadata<tyr::planning::SharedStateBuilderView<Kinds>>, Kinds>
                 && tyr::planning::StateBuilderViewConcept<const StateWithoutMetadata<tyr::planning::SharedStateBuilderView<Kinds>>&, Kinds>
                 && tyr::planning::StateBuilderViewConcept<StateWithoutMetadata<tyr::planning::StateBuilderView<Kinds>>&, Kinds>
                 && !tyr::planning::StateBuilderViewConcept<volatile StateWithoutMetadata<tyr::planning::SharedStateBuilderView<Kinds>>&, Kinds>)
                && ...);
    }(StateKinds {}));

template<typename T>
concept Packable = requires(const T& value) { value.pack(); };

// A node's builder (borrowed or owned) reads its state as its child holds it (urd::ReadsAs: one of its forms' views), and packs into its record: its state's
// key and its metric, trivially copied. A packed node is its record, read as its state's StateView; it packs no
// further. A node's builder holds its state by its handle: it is moved, never copied.
static_assert(
    []<typename... Kinds>(boost::mp11::mp_list<Kinds...>)
    {
        return ((urd::ReadsAs<decltype(std::declval<const tyr::planning::NodeBuilderView<Kinds>&>().state()), tyr::planning::State<Kinds>>
                 && std::same_as<decltype(std::declval<const tyr::planning::OwnedNodeRecordView<Kinds>&>().state()), tyr::planning::StateView<Kinds>>
                 && Packable<tyr::planning::NodeBuilderView<Kinds>> && Packable<tyr::planning::OwnedNodeBuilderView<Kinds>>
                 && Packable<tyr::planning::OwnedLabeledNodeBuilderView<Kinds>> && !Packable<tyr::planning::OwnedNodeRecordView<Kinds>>
                 && !Packable<tyr::planning::OwnedLabeledNodeRecordView<Kinds>> && std::is_trivially_copyable_v<urd::data<tyr::planning::Node<Kinds>>>
                 && std::is_trivially_copyable_v<urd::data<tyr::planning::LabeledNode<Kinds>>> && std::copy_constructible<tyr::planning::NodeBuilder<Kinds>>
                 && std::move_constructible<tyr::planning::NodeBuilder<Kinds>> && std::equality_comparable<tyr::planning::NodeBuilderView<Kinds>>
                 && std::equality_comparable<tyr::planning::OwnedNodeRecordView<Kinds>>)
                && ...);
    }(StateKinds {}));

namespace tyr::tests
{
namespace
{
/// A pool handle other than the none and the empty one: a tree's (its root and its size) or a set's index.
template<typename Handle>
Handle some_handle()
{
    if constexpr (std::constructible_from<Handle, int, int>)
        return Handle(1, 0);
    else
        return Handle(1);
}

template<TaskKind Kind>
void expect_packed_state_identity()
{
    using Data = urd::data<tyr::planning::State<Kind>>;
    // A state's storages are keys: their pools' handles (urd::compressed_form); its timeline and monitors their records'.
    using FactKey = urd::key<tyr::planning::FactStorage<Kind>>;
    using AtomKey = urd::key<tyr::planning::AtomStorage<Kind>>;
    using NumericKey = urd::key<tyr::planning::NumericStorage<Kind>>;
    using AgendaKey = urd::key<tyr::planning::Timeline>;
    using MonitorKey = urd::key<tyr::planning::Monitors<Kind>>;
    using FactHandle = typename FactKey::value_type;
    using AtomHandle = typename AtomKey::value_type;
    using NumericHandle = typename NumericKey::value_type;
    using AgendaHandle = typename AgendaKey::value_type;
    auto facts = FactKey {};
    auto derived = AtomKey {};
    auto numeric = NumericKey {};
    const auto agenda = AgendaKey {};
    const auto monitors = MonitorKey {};
    const auto base = Data(facts, derived, numeric, agenda, monitors);
    const auto hash = urd::Hash<Data> {};
    derived = AtomKey(some_handle<AtomHandle>());
    const auto extended = Data(facts, derived, numeric, agenda, monitors);
    EXPECT_NE(base.atom_storage, extended.atom_storage);
    EXPECT_EQ(base, extended);
    EXPECT_EQ(hash(base), hash(extended));

    facts = FactKey(some_handle<FactHandle>());
    const auto changed_facts = Data(facts, derived, numeric, agenda, monitors);
    EXPECT_NE(base, changed_facts);
    numeric = NumericKey(some_handle<NumericHandle>());
    const auto changed_numeric = Data(base.fact_storage, derived, numeric, agenda, monitors);
    EXPECT_NE(base, changed_numeric);
    // A state's agenda (its running durative actions) identifies it too.
    const auto changed_agenda = Data(base.fact_storage, derived, base.numeric_storage, AgendaKey(AgendaHandle(1)), monitors);
    EXPECT_NE(base, changed_agenda);
    // Its monitors (PDDL 3: the formulas its plan has left to meet) identify it too.
    using MonitorHandle = typename MonitorKey::value_type;
    const auto changed_monitors = Data(base.fact_storage, derived, base.numeric_storage, agenda, MonitorKey(MonitorHandle(1)));
    EXPECT_NE(base, changed_monitors);
}

template<TaskKind Kind>
void expect_state_builder_identity()
{
    using Builder = urd::builder<tyr::planning::State<Kind>, tyr::planning::StateRepository<Kind>>;
    auto base = Builder {};
    if constexpr (std::same_as<Kind, GroundTag>)
        base.fact_storage.values = { 1, 0 };
    else
        base.fact_storage.indices.insert(0);
    base.numeric_storage.values = { 3.0 };
    auto other = urd::clone(base);
    base.set(urd::index<tyr::planning::State<Kind>>(0));
    other.set(urd::index<tyr::planning::State<Kind>>(1));
    for (const auto bit : { 0U, 1U, 2U })
        other.atom_storage.indices.insert(bit);
    EXPECT_TRUE(urd::EqualTo<Builder> {}(base, other));
    EXPECT_EQ(urd::Hash<Builder> {}(base), urd::Hash<Builder> {}(other));

    if constexpr (std::same_as<Kind, GroundTag>)
        other.fact_storage.values.front() = 0;
    else
        other.fact_storage.indices.erase(0);
    EXPECT_FALSE(urd::EqualTo<Builder> {}(base, other));
    other = urd::clone(base);
    other.numeric_storage.values.front() = 4.0;
    EXPECT_FALSE(urd::EqualTo<Builder> {}(base, other));
}

template<TaskKind Kind>
void expect_state_builder_lifecycle(const tyr::planning::TaskPtr<Kind>& task)
{
    using Builder = urd::builder<tyr::planning::State<Kind>, tyr::planning::StateRepository<Kind>>;
    using Fact = urd::data<tyr::formalism::FDRFact<formalism::FluentTag>>;
    using Atom = urd::index<tyr::formalism::Atom<GroundTag, formalism::DerivedTag>>;
    using Numeric = urd::index<tyr::formalism::FunctionTerm<GroundTag, formalism::FluentTag>>;
    const auto variable = urd::index<tyr::formalism::FDRVariable<formalism::FluentTag>>(0);
    auto source = Builder {};
    auto target = Builder {};
    // A builder mutates; its storages are read through their views, through a state repository of its task.
    const auto repository = tyr::planning::StateRepository<Kind>::create(task);
    const auto facts = [&](const Builder& state) { return urd::resolve(state.fact_storage, *repository); };
    const auto atoms = [&](const Builder& state) { return urd::resolve(state.atom_storage, *repository); };
    const auto numerics = [&](const Builder& state) { return urd::resolve(state.numeric_storage, *repository); };
    if constexpr (std::same_as<Kind, GroundTag>)
    {
        source.resize_fluent_facts(1);
        target.resize_fluent_facts(1);
    }
    source.set(urd::index<tyr::planning::State<Kind>>(7));
    target.set(urd::index<tyr::planning::State<Kind>>(8));
    source.set(Fact(variable, tyr::formalism::FDRValue(1)));
    source.set(Numeric(2), 3);
    source.set(Atom(0));
    target.set(Atom(1));
    EXPECT_TRUE(std::isnan(numerics(source).get(Numeric(0))));
    EXPECT_TRUE(std::isnan(numerics(source).get(Numeric(99))));
    source.set(Numeric(1), std::numeric_limits<ygg::float_t>::quiet_NaN());
    EXPECT_TRUE(std::isnan(numerics(source).get(Numeric(1))));

    urd::build_from(facts(source), target.fact_storage);
    urd::build_from(numerics(source), target.numeric_storage);
    EXPECT_EQ(target.index, urd::index<tyr::planning::State<Kind>>(8));
    EXPECT_EQ(facts(target).get(variable), tyr::formalism::FDRValue(1));
    EXPECT_EQ(numerics(target).get(Numeric(2)), 3);
    EXPECT_TRUE(std::isnan(numerics(target).get(Numeric(0))));
    EXPECT_FALSE(atoms(target).test(Atom(0)));
    EXPECT_TRUE(atoms(target).test(Atom(1)));

    source.set(Fact(variable, tyr::formalism::FDRValue::none()));
    source.set(Numeric(2), 4);
    std::swap(source, target);
    EXPECT_EQ(source.index, urd::index<tyr::planning::State<Kind>>(8));
    EXPECT_EQ(facts(source).get(variable), tyr::formalism::FDRValue(1));
    EXPECT_EQ(numerics(source).get(Numeric(2)), 3);
    EXPECT_FALSE(atoms(source).test(Atom(0)));
    EXPECT_TRUE(atoms(source).test(Atom(1)));
    EXPECT_EQ(target.index, urd::index<tyr::planning::State<Kind>>(7));
    EXPECT_EQ(facts(target).get(variable), tyr::formalism::FDRValue::none());
    EXPECT_EQ(numerics(target).get(Numeric(2)), 4);
    EXPECT_TRUE(atoms(target).test(Atom(0)));
    EXPECT_FALSE(atoms(target).test(Atom(1)));

    source.clear_extended_part();
    EXPECT_TRUE(source.atom_storage.indices.empty());
    EXPECT_EQ(source.index, urd::index<tyr::planning::State<Kind>>(8));
    EXPECT_EQ(facts(source).get(variable), tyr::formalism::FDRValue(1));
    EXPECT_EQ(numerics(source).get(Numeric(2)), 3);
    target.clear_unextended_part();
    EXPECT_TRUE(std::ranges::empty(facts(target).facts()));
    EXPECT_TRUE(target.numeric_storage.values.empty());
    EXPECT_EQ(target.index, urd::index<tyr::planning::State<Kind>>(7));
    EXPECT_TRUE(atoms(target).test(Atom(0)));

    target.clear();
    EXPECT_TRUE(target.index.is_none());
    EXPECT_TRUE(std::ranges::empty(facts(target).facts()));
    EXPECT_TRUE(target.atom_storage.indices.empty());
    EXPECT_TRUE(target.numeric_storage.values.empty());
}

template<typename V>
auto derived_names(const V& state)
{
    auto result = urd::Store<urd::sequence<std::string>> {};
    for (const auto atom : state.template atoms<formalism::DerivedTag>())
        result.push_back(atom.predicate().name().str());
    std::ranges::sort(result);
    return result;
}

template<TaskKind Kind>
void expect_borrowed_builder_view(const tyr::planning::TaskPtr<Kind>& task,
                                  tyr::planning::StateRepository<Kind>& repository,
                                  const std::type_identity_t<tyr::planning::StateBuilderView<Kind>>& registered,
                                  tyr::formalism::ActionRowView label)
{
    const auto num_states = registered.context().template size<::tyr::planning::State<Kind>>();
    auto pool = urd::Store<urd::slots<urd::builder<tyr::planning::State<Kind>, tyr::planning::StateRepository<Kind>>>> {};
    auto owned = pool.make_unique();
    owned->assign(registered);
    const auto state = urd::resolve(*owned, registered.context());
    EXPECT_TRUE(std::ranges::equal(state.template atoms<formalism::FluentTag>(), registered.template atoms<formalism::FluentTag>()));
    EXPECT_TRUE(std::ranges::equal(state.template atoms<formalism::DerivedTag>(), registered.template atoms<formalism::DerivedTag>()));
    EXPECT_TRUE(std::ranges::equal(state.template fterm_values<formalism::FluentTag>(), registered.template fterm_values<formalism::FluentTag>()));
    static_assert(std::same_as<decltype(state), const tyr::planning::StateBuilderView<Kind>>);
    const auto formatting_view = StateFormattingView<tyr::planning::StateBuilderView<Kind>> { &state };
    static_assert(tyr::planning::IterableViewStateConcept<decltype(formatting_view)>);
    static_assert(!tyr::planning::StateBuilderViewConcept<decltype(formatting_view), Kind>);
    const auto markerless_state = StateWithoutMetadata(state);
    EXPECT_TRUE(std::ranges::equal(markerless_state.template atoms<formalism::FluentTag>(), state.template atoms<formalism::FluentTag>()));
    const auto node = tyr::tests::node_of_state<Kind>(state, 3);
    auto labeled_state = registered.context().state_builder();
    labeled_state->assign(state);
    auto labeled_builder = tyr::planning::LabeledNodeBuilder<Kind> {};
    labeled_builder.label = tyr::tests::transition_of(repository, label);
    urd::builder_of(labeled_builder.node, registered.context().builders()) =
        tyr::planning::NodeBuilder<Kind> { .index = {}, .state = std::move(labeled_state), .metric = 3, .total_cost = 3, .total_time = 0 };
    const auto labeled = tyr::planning::OwnedLabeledNodeBuilderView<Kind>(std::move(labeled_builder), &registered.context());
    static_assert(Packable<decltype(labeled)>);
    EXPECT_EQ(labeled.node(), tyr::planning::NodeBuilderView<Kind>(node));
    // Packed, a built node not interned has no key; interned (urd's generic insert), its record names it.
    EXPECT_TRUE(labeled.pack().node.is_none());
    const auto packed = tyr::planning::OwnedLabeledNodeRecordView<Kind>(tyr::tests::labeled_record<Kind>(repository, labeled), &registered.context());
    EXPECT_EQ(tyr::tests::label_binding(packed.label()), label);
    EXPECT_EQ(tyr::tests::label_binding(tyr::tests::unpacked(packed).label()), label);
    EXPECT_EQ(fmt::format("{}", labeled.node()), fmt::format("{}", node));

    EXPECT_EQ(node.metric(), 3);
    EXPECT_EQ(labeled.node().metric(), 3);
    EXPECT_EQ(tyr::tests::label_binding(labeled.label()), label);
    const auto formatted_node = fmt::format("{}", node);
    EXPECT_NE(formatted_node.find("metric=3"), std::string::npos);
    EXPECT_EQ(formatted_node.find("index = "), std::string::npos);
    EXPECT_NE(fmt::format("{}", labeled).find(label.relation().name().str()), std::string::npos);
    EXPECT_EQ(&state.numeric_storage().values(), &owned->numeric_storage.values);
    EXPECT_EQ(&state.numeric_storage().values(), &owned->numeric_storage.values);
    EXPECT_EQ(&state.context(), &registered.context());
    EXPECT_EQ(&*state.context().task(), &*registered.context().task());
    EXPECT_EQ(state.formalism_repository(), registered.formalism_repository());
    EXPECT_TRUE(
        std::ranges::equal(state.template atom_indices<::tyr::formalism::StaticTag>(), registered.template atom_indices<::tyr::formalism::StaticTag>()));
    EXPECT_TRUE(std::ranges::equal(state.fluent_fact_index_values(), registered.fluent_fact_index_values()));
    EXPECT_TRUE(
        std::ranges::equal(state.template atom_indices<::tyr::formalism::DerivedTag>(), registered.template atom_indices<::tyr::formalism::DerivedTag>()));
    EXPECT_TRUE(std::ranges::equal(state.template fterm_index_values<::tyr::formalism::StaticTag>(),
                                   registered.template fterm_index_values<::tyr::formalism::StaticTag>()));
    EXPECT_TRUE(std::ranges::equal(state.template fterm_index_values<::tyr::formalism::FluentTag>(),
                                   registered.template fterm_index_values<::tyr::formalism::FluentTag>()));
    EXPECT_TRUE(std::ranges::equal(state.template atoms<formalism::StaticTag>(), registered.template atoms<formalism::StaticTag>()));
    EXPECT_TRUE(std::ranges::equal(state.fluent_facts(), registered.fluent_facts()));
    EXPECT_TRUE(std::ranges::equal(state.template atoms<formalism::FluentTag>(), registered.template atoms<formalism::FluentTag>()));
    EXPECT_TRUE(std::ranges::equal(state.template atoms<formalism::DerivedTag>(), registered.template atoms<formalism::DerivedTag>()));
    const auto check_filtered = [&]<formalism::FactKind F>()
    {
        auto indices = registered.template atoms<F>() | std::views::transform([](auto atom) { return atom.index(); });
        EXPECT_TRUE(std::ranges::equal(registered.template atom_indices<F>(), indices));
        EXPECT_TRUE(std::ranges::equal(state.template atom_indices<F>(), indices));
        if constexpr (!std::same_as<F, formalism::StaticTag>)
        {
            if constexpr (std::same_as<F, formalism::FluentTag>)
                EXPECT_TRUE(std::ranges::equal(urd::resolve(owned->fact_storage, registered.context()).atoms(), indices));
            else
                EXPECT_TRUE(std::ranges::equal(urd::resolve(owned->atom_storage, registered.context()).atoms(), indices));
        }
        for (const auto atom : registered.template atoms<F>())
        {
            auto expected = urd::Store<urd::sequence<tyr::formalism::AtomView<GroundTag, F>>> {};
            for (const auto candidate : registered.template atoms<F>())
                if (candidate.predicate() == atom.predicate())
                    expected.push_back(candidate);
            // The temporary state and predicate wrappers expire before traversal.
            auto borrowed = urd::resolve(*owned, registered.context()).atoms(atom.predicate());
            auto indexed = registered.atoms(atom.predicate());
            EXPECT_TRUE(std::ranges::equal(borrowed, expected));
            EXPECT_TRUE(std::ranges::equal(indexed, expected));
        }
        auto foreign_repository = tyr::formalism::Repository();
        auto foreign_data = urd::data<formalism::Predicate<F>>(std::string("foreign"), 0);
        const auto foreign = foreign_repository.insert(foreign_data).first;
        auto absent = state.atoms(foreign);
        EXPECT_TRUE(absent.begin() == absent.end());
    };
    check_filtered.template operator()<formalism::StaticTag>();
    check_filtered.template operator()<formalism::FluentTag>();
    check_filtered.template operator()<formalism::DerivedTag>();
    EXPECT_TRUE(
        std::ranges::equal(state.template fterm_values<::tyr::formalism::StaticTag>(), registered.template fterm_values<::tyr::formalism::StaticTag>()));
    EXPECT_TRUE(
        std::ranges::equal(state.template fterm_values<::tyr::formalism::FluentTag>(), registered.template fterm_values<::tyr::formalism::FluentTag>()));
    for (const auto atom : registered.template atoms<formalism::StaticTag>())
    {
        EXPECT_EQ(state.test(atom.index()), registered.test(atom));
        EXPECT_EQ(state.test(atom), registered.test(atom));
    }
    for (const auto fact : registered.fluent_facts())
    {
        EXPECT_EQ(state.value(fact.variable().index()), fact.value());
        EXPECT_EQ(state.value(fact.variable()), fact.value());
        EXPECT_TRUE(state.test(fact.atom().value()));
        EXPECT_TRUE(registered.test(fact.atom().value()));
        EXPECT_EQ(fact.atom_index(), fact.atom().value().index());
        const auto unassigned =
            urd::resolve(urd::data<tyr::formalism::FDRFact<formalism::FluentTag>>(fact.variable().index(), tyr::formalism::FDRValue::none()), fact.context());
        EXPECT_FALSE(unassigned.atom_index());
        EXPECT_FALSE(unassigned.atom());
    }
    for (const auto atom : registered.template atoms<formalism::DerivedTag>())
    {
        EXPECT_EQ(state.test(atom.index()), registered.test(atom));
        EXPECT_EQ(state.test(atom), registered.test(atom));
    }
    for (const auto& [fterm, value] : registered.template fterm_values<::tyr::formalism::StaticTag>())
    {
        EXPECT_EQ(state.value(fterm.index()), value);
        EXPECT_EQ(state.value(fterm), value);
    }
    for (const auto& [fterm, value] : registered.template fterm_values<::tyr::formalism::FluentTag>())
    {
        EXPECT_EQ(state.value(fterm.index()), value);
        EXPECT_EQ(state.value(fterm), value);
    }

    const auto num_variables = task->fdr_context()->variables().size();
    auto predicate_data = urd::data<formalism::Predicate<formalism::FluentTag>>(std::string("unregistered"), 0);
    auto atom_binding_data = urd::data<ygg::Row<formalism::Predicate<formalism::FluentTag>>> {};
    atom_binding_data.relation = task->repository()->insert(predicate_data).first.index();
    auto atom_data = urd::data<tyr::formalism::Atom<GroundTag, formalism::FluentTag>>(task->repository()->insert(atom_binding_data).first.index());
    const auto absent_atom = task->repository()->insert(atom_data).first;
    EXPECT_FALSE(state.test(absent_atom));
    EXPECT_FALSE(registered.test(absent_atom));
    EXPECT_EQ(task->fdr_context()->variables().size(), num_variables);

    auto moved = std::move(owned);
    EXPECT_FALSE(owned);
    EXPECT_EQ(&state.numeric_storage().values(), &moved->numeric_storage.values);
    auto numeric = registered.template fterm_values<::tyr::formalism::FluentTag>();
    ASSERT_NE(numeric.begin(), numeric.end());
    const auto [fterm, value] = *numeric.begin();
    moved->set(fterm, value + 1);
    EXPECT_EQ(state.value(fterm), value + 1);
    EXPECT_EQ(registered.value(fterm), value);
    EXPECT_EQ(registered.context().template size<::tyr::planning::State<Kind>>(), num_states);
    if constexpr (std::same_as<Kind, GroundTag>)
    {
        auto& values = moved->fact_storage.values;
        std::ranges::fill(values, static_cast<ygg::uint_t>(0));
    }
    else
        moved->fact_storage.indices.clear();
    EXPECT_TRUE(std::ranges::empty(urd::resolve(moved->fact_storage, registered.context()).atoms()));
    for (const auto atom : registered.template atoms<formalism::FluentTag>())
    {
        auto filtered = state.atoms(atom.predicate());
        EXPECT_TRUE(filtered.begin() == filtered.end());
        EXPECT_FALSE(state.test(atom));
        EXPECT_TRUE(registered.test(atom));
    }
}

/// A storage S of a state builder looked up in its pool (find_built, with `hints`: its parent's, or none): nothing is
/// stored (the pool keeps its size), and it is found exactly where inserting it stores nothing, under the key inserting
/// gives; then it is found.
template<typename S, TaskKind Kind, typename Storage, typename... Hints>
void expect_lookup_as_insert(planning::StateRepository<Kind>& repository, const Storage& storage, const Hints&... hints)
{
    const auto size = repository.template size<S>();
    const auto found = repository.find_built(storage, hints...);
    EXPECT_EQ(repository.template size<S>(), size);
    const auto [inserted, stored] = repository.insert_built(storage, hints...);
    EXPECT_EQ(found.has_value(), !stored);
    if (found.has_value())
    {
        EXPECT_EQ(found->index(), inserted.index());
    }
    const auto again = repository.find_built(storage, hints...);
    ASSERT_TRUE(again.has_value());
    EXPECT_EQ(again.value().index(), inserted.index());
}

/// Each storage of a successor's builder looked up in its pool, without a hint and with its parent's (SuccessorHint::of,
/// where the parent's storage is the repository's): expect_lookup_as_insert.
template<TaskKind Kind>
void expect_pool_lookups(planning::StateRepository<Kind>& repository,
                         const urd::builder<planning::State<Kind>, planning::StateRepository<Kind>>& state,
                         const planning::StateBuilderView<Kind>& parent,
                         const planning::StateDelta& delta)
{
    const auto found_hint = planning::SuccessorHint<Kind>::of(parent, delta, repository);
    ASSERT_TRUE(found_hint.has_value());
    const auto& hint = found_hint.value();
    // With the hint first: the unhinted lookup then finds what the hinted insert stored.
    expect_lookup_as_insert<planning::FactStorage<Kind>>(repository, state.fact_storage, hint);
    expect_lookup_as_insert<planning::FactStorage<Kind>>(repository, state.fact_storage);
    expect_lookup_as_insert<planning::AtomStorage<Kind>>(repository, state.atom_storage, hint);
    expect_lookup_as_insert<planning::AtomStorage<Kind>>(repository, state.atom_storage);
    expect_lookup_as_insert<planning::NumericStorage<Kind>>(repository, state.numeric_storage, hint);
    expect_lookup_as_insert<planning::NumericStorage<Kind>>(repository, state.numeric_storage);
}

/// Every applicable action's successor must come with its exact changes, and registering it with them must not change the result.
template<TaskKind Kind>
void expect_generated_successor_deltas(tyr::planning::SuccessorGenerator<Kind>& generator,
                                       tyr::planning::StateRepository<Kind>& repository,
                                       tyr::planning::AxiomEvaluator<Kind>& axioms,
                                       const tyr::planning::MonitorProgram<Kind>& monitors,
                                       const std::type_identity_t<tyr::planning::NodeBuilderView<Kind>>& parent)
{
    const auto bindings = tyr::tests::get_applicable_action_bindings(generator, parent, {});
    ASSERT_FALSE(bindings.empty());
    for (const auto binding : bindings)
    {
        const auto register_generated = [&](bool with_parent)
        {
            auto builder = repository.state_builder();
            auto delta = tyr::planning::StateDelta {};
            auto builder_successor = tyr::tests::successor_into<Kind>(repository, std::move(builder));
            EXPECT_TRUE(generator.generate_successor(parent, binding, monitors, builder_successor));
            builder = std::move(builder_successor.state);
            delta = std::move(builder_successor.delta);
            auto expected = tyr::planning::StateDelta {};
            tyr::planning::compute_state_delta(
                tyr::planning::StateContext { (*tyr::tests::built_state(parent).context().task()), tyr::tests::built_state(parent) },
                tyr::planning::StateContext { repository, *builder },
                expected);
            EXPECT_EQ(delta, expected);
            if (with_parent)
                tyr::tests::register_state(repository, axioms, *builder, tyr::tests::built_state(parent), delta);
            else
                tyr::tests::register_state(repository, axioms, *builder);
            return repository.share(std::move(builder));
        };
        const auto with_parent = register_generated(true);
        const auto without_parent = register_generated(false);
        EXPECT_EQ(with_parent, without_parent);
        EXPECT_TRUE(std::ranges::equal(with_parent.fluent_fact_index_values(), without_parent.fluent_fact_index_values()));
        EXPECT_TRUE(std::ranges::equal(with_parent.template fterm_index_values<tyr::formalism::FluentTag>(),
                                       without_parent.template fterm_index_values<tyr::formalism::FluentTag>()));
    }
}

template<TaskKind Kind>
void expect_registered_closures_and_transition_costs(const tyr::planning::TaskPtr<Kind>& task, bool concurrent)
{
    SCOPED_TRACE(concurrent ? "concurrent storage" : "sequential storage");
    const auto context = ygg::ExecutionContext::create(1);
    auto axioms = tyr::planning::AxiomEvaluator<Kind>::create(task, context);
    auto monitors = tyr::planning::MonitorProgram<Kind>::create(task, context);
    auto generator = tyr::planning::SuccessorGenerator<Kind>::create(task, context);
    auto repository = tyr::planning::StateRepository<Kind>::create(task, concurrent);
    {
        const void* released_builder = nullptr;
        auto temporary_repository = tyr::planning::StateRepository<Kind>::create(task);
        const auto packed = [&]
        {
            const auto state = temporary_repository->share(temporary_repository->initial_state(*axioms));
            released_builder = &state.numeric_storage().values();
            return state.pack();
        }();
        auto recycled_builder = packed.context().state_builder();
        EXPECT_EQ(&recycled_builder->numeric_storage.values, released_builder);
        recycled_builder = {};
        EXPECT_EQ(packed.unpack().pack(), packed);
        EXPECT_EQ(packed.context().template size<::tyr::planning::State<Kind>>(), 1);
    }

    const auto initial = tyr::tests::owned_initial_node(*repository, *axioms);
    const auto successors = tyr::tests::get_labeled_successor_nodes(*generator, initial, {}, *repository, *axioms, *monitors);
    ASSERT_EQ(successors.size(), 2);
    const auto cheap =
        std::ranges::find_if(successors, [](const auto& next) { return tyr::tests::label_binding(next.label()).relation().name().str() == "cheap"; });
    const auto expensive =
        std::ranges::find_if(successors, [](const auto& next) { return tyr::tests::label_binding(next.label()).relation().name().str() == "expensive"; });
    ASSERT_NE(cheap, successors.end());
    ASSERT_NE(expensive, successors.end());
    EXPECT_EQ(tyr::tests::built_state(cheap->node()), tyr::tests::built_state(expensive->node()));
    EXPECT_EQ(cheap->node().metric(), 1);
    EXPECT_EQ(expensive->node().metric(), 7);
    const auto packed = tyr::planning::OwnedLabeledNodeRecordView<Kind>(tyr::tests::labeled_record<Kind>(*repository, *cheap), repository.get());
    EXPECT_EQ(tyr::tests::label_binding(packed.label()), tyr::tests::label_binding(cheap->label()));
    EXPECT_EQ(packed.node().state(), tyr::tests::built_state(cheap->node()).pack());
    EXPECT_EQ(packed.node().metric(), cheap->node().metric());
    // The packed node names the stored node: the cheap one's, interned once, not the expensive one's.
    EXPECT_EQ(packed.node().index(), tyr::tests::interned_node<Kind>(*repository, urd::built_view(cheap->node())));
    EXPECT_NE(packed.node().index(), tyr::tests::interned_node<Kind>(*repository, urd::built_view(expensive->node())));
    EXPECT_EQ(tyr::tests::label_binding(tyr::tests::unpacked(packed).label()), tyr::tests::label_binding(cheap->label()));
    EXPECT_EQ(tyr::tests::unpacked(packed).node(), cheap->node());

    EXPECT_EQ(repository->template size<::tyr::planning::State<Kind>>(), 2);
    EXPECT_EQ(derived_names(tyr::tests::built_state(cheap->node())), (urd::Store<urd::sequence<std::string>> { "live" }));
    EXPECT_EQ(derived_names(tyr::tests::built_state(expensive->node())), derived_names(tyr::tests::built_state(cheap->node())));
    expect_borrowed_builder_view(task, *repository, tyr::tests::built_state(cheap->node()), tyr::tests::label_binding(cheap->label()));

    const auto expect_duplicate = [&](const auto& state)
    {
        const auto packed_state = state.pack();
        const auto unpacked = packed_state.unpack();
        EXPECT_EQ(packed_state.index(), state.pack().index());
        EXPECT_EQ(&packed_state.context(), repository.get());
        EXPECT_EQ(unpacked, state);
        EXPECT_EQ(unpacked.pack(), packed_state);
        EXPECT_TRUE(std::ranges::equal(unpacked.fluent_fact_index_values(), state.fluent_fact_index_values()));
        EXPECT_EQ(derived_names(unpacked), derived_names(state));
        EXPECT_TRUE(std::ranges::equal(unpacked.template fterm_index_values<::tyr::formalism::FluentTag>(),
                                       state.template fterm_index_values<::tyr::formalism::FluentTag>()));

        auto builder = repository->state_builder();
        builder->assign_unextended_part(state);
        const auto derived = urd::resolve(builder->atom_storage, *repository).atoms();
        EXPECT_EQ(derived.begin(), derived.end());
        tyr::tests::register_state(*repository, *axioms, *builder);
        const auto duplicate = repository->share(std::move(builder));
        EXPECT_EQ(duplicate, state);
        EXPECT_EQ(derived_names(duplicate), derived_names(state));
        EXPECT_EQ(derived_names(repository->share(repository->registered_state(duplicate.pack().index()))), derived_names(state));

        // A copy of its record, held outside the repository (not registered), unpacks to the same state without an index.
        const auto held = *(*repository)[state.pack().index()];
        const auto unpacked_held = urd::resolve(held, *repository).unpack();
        EXPECT_TRUE(std::ranges::equal(unpacked_held.fluent_fact_index_values(), state.fluent_fact_index_values()));
        EXPECT_EQ(derived_names(unpacked_held), derived_names(state));

        // A builder's view unpacks to its builder itself: nothing is checked out.
        EXPECT_EQ(&urd::record(state.unpack()), &urd::record(state));

        // A node's state, a child, unpacks as the form it holds: interned (by its key, its index kept), built (its
        // builder itself) and a record of its own.
        auto interned = tyr::planning::NodeBuilder<Kind> {};
        interned.state = state.pack().index();
        const auto unpacked_interned = urd::resolve(interned, *repository).state().unpack();
        EXPECT_EQ(unpacked_interned, state);
        EXPECT_EQ(unpacked_interned.pack(), packed_state);
        const auto built = tyr::planning::NodeBuilder<Kind> { .index = {},
                                                              .state = repository->registered_state(state.pack().index()),
                                                              .metric = 0,
                                                              .total_cost = 0,
                                                              .total_time = 0 };
        const auto unpacked_built = urd::resolve(built, *repository).state().unpack();
        EXPECT_EQ(&urd::record(unpacked_built), &urd::built(built.state));
        EXPECT_EQ(unpacked_built, state);
        auto recorded = tyr::planning::NodeBuilder<Kind> {};
        recorded.state = urd::make_owned<urd::data<tyr::planning::State<Kind>>>(held);
        const auto unpacked_recorded = urd::resolve(recorded, *repository).state().unpack();
        EXPECT_EQ(unpacked_recorded, state);
        EXPECT_EQ(derived_names(unpacked_recorded), derived_names(state));

        // Its storages' keys read as its storages, unpacked from their pools, through the repository.
        EXPECT_EQ(repository->view(held.atom_storage).indices(), state.atom_storage().indices());
        EXPECT_EQ(repository->view(held.numeric_storage).values(), state.numeric_storage().values());
    };
    expect_duplicate(tyr::tests::built_state(cheap->node()));

    // Registering a successor relative to its parent may use delta insertion, which must not change the result.
    const auto expect_delta_registration = [&](const auto& parent)
    {
        auto fluent_facts = parent.fluent_fact_index_values();
        auto facts = urd::Store<urd::sequence<std::ranges::range_value_t<decltype(fluent_facts)>>>();
        std::ranges::copy(fluent_facts, std::back_inserter(facts));
        ASSERT_FALSE(facts.empty());
        const auto deleted = [](auto fact)
        {
            fact.value = formalism::FDRValue::none();
            return fact;
        };
        const auto expect_same_with_and_without_parent = [&](auto&& change)
        {
            const auto register_successor = [&](bool with_parent)
            {
                auto builder = repository->state_builder();
                builder->assign_unextended_part(parent);
                change(*builder);
                auto delta = tyr::planning::StateDelta {};
                tyr::planning::compute_state_delta(tyr::planning::StateContext { *parent.context().task(), parent },
                                                   tyr::planning::StateContext { *repository, *builder },
                                                   delta);
                if (with_parent)
                {
                    tyr::tests::expect_pool_lookups(*repository, *builder, parent, delta);
                    tyr::tests::register_state(*repository, *axioms, *builder, parent, delta);
                }
                else
                    tyr::tests::register_state(*repository, *axioms, *builder);
                return repository->share(std::move(builder));
            };
            const auto with_parent = register_successor(true);
            const auto without_parent = register_successor(false);
            EXPECT_EQ(with_parent, without_parent);
            EXPECT_TRUE(std::ranges::equal(with_parent.fluent_fact_index_values(), without_parent.fluent_fact_index_values()));
            EXPECT_EQ(derived_names(with_parent), derived_names(without_parent));
        };

        expect_same_with_and_without_parent([](auto&) {});
        expect_same_with_and_without_parent([&](auto& builder) { builder.set(deleted(facts.back())); });  // Shrinks lifted bitsets.
        expect_same_with_and_without_parent(
            [&](auto& builder)
            {
                builder.set(deleted(facts.front()));
                builder.set(facts.front());  // Cancels the deletion.
            });
        expect_same_with_and_without_parent(
            [&](auto& builder)
            {
                for (const auto& fact : facts)
                    builder.set(deleted(fact));
            });

        auto fterm_values = parent.template fterm_index_values<formalism::FluentTag>();
        if (fterm_values.begin() != fterm_values.end())
        {
            const auto [fterm, value] = *fterm_values.begin();
            expect_same_with_and_without_parent([&](auto& builder) { builder.set(fterm, value + 1); });
        }
    };
    expect_delta_registration(tyr::tests::built_state(cheap->node()));
    expect_generated_successor_deltas(*generator, *repository, *axioms, *monitors, initial);
    expect_generated_successor_deltas(*generator, *repository, *axioms, *monitors, urd::built_view(cheap->node()));

    const auto bindings = tyr::tests::get_applicable_action_bindings(*generator, urd::built_view(cheap->node()), {});
    const auto raise = std::ranges::find_if(bindings, [](const auto binding) { return binding.relation().name().str() == "raise"; });
    const auto disable = std::ranges::find_if(bindings, [](const auto binding) { return binding.relation().name().str() == "disable"; });
    ASSERT_NE(raise, bindings.end());
    ASSERT_NE(disable, bindings.end());
    const auto raised = [&]
    {
        if (!concurrent)
            return tyr::tests::get_successor_node(*generator, urd::built_view(cheap->node()), *raise, *repository, *axioms, *monitors);

        const auto worker_context = ygg::ExecutionContext::create(1);
        auto worker_axioms = axioms->make_worker(worker_context);
        auto worker_monitors = monitors->make_worker(worker_context);
        auto worker_generator = generator->make_worker(worker_context);
        auto worker_repository = repository->make_worker();
        // Both threads generate the successor of the root's node many times at once, each into its own repository: a
        // successor's labeled node takes its parts from its own repository's builders, never from the node's (the root's
        // builder storage is not thread-safe).
        constexpr auto rounds = 200;
        auto start = std::barrier(2);
        auto first =
            std::async(std::launch::async,
                       [&]
                       {
                           start.arrive_and_wait();
                           for (auto round = 1; round < rounds; ++round)
                               static_cast<void>(tyr::tests::get_successor_node(*generator, urd::built_view(cheap->node()), *raise, *repository, *axioms, *monitors));
                           return tyr::tests::get_successor_node(*generator, urd::built_view(cheap->node()), *raise, *repository, *axioms, *monitors);
                       });
        auto second = std::async(
            std::launch::async,
            [&]
            {
                start.arrive_and_wait();
                for (auto round = 1; round < rounds; ++round)
                    static_cast<void>(
                        tyr::tests::get_successor_node(*worker_generator, urd::built_view(cheap->node()), *raise, *worker_repository, *worker_axioms, *worker_monitors));
                return tyr::tests::get_successor_node(*worker_generator, urd::built_view(cheap->node()), *raise, *worker_repository, *worker_axioms, *worker_monitors);
            });
        auto first_node = first.get();
        const auto second_node = second.get();
        EXPECT_EQ(first_node, second_node);
        EXPECT_EQ(derived_names(tyr::tests::built_state(first_node)), derived_names(tyr::tests::built_state(second_node)));
        return first_node;
    }();
    EXPECT_NE(tyr::tests::built_state(raised), tyr::tests::built_state(cheap->node()));
    EXPECT_EQ(derived_names(tyr::tests::built_state(raised)), (urd::Store<urd::sequence<std::string>> { "live", "ready" }));
    EXPECT_EQ(repository->template size<::tyr::planning::State<Kind>>(), 3);
    {
        auto pool = urd::Store<urd::slots<urd::builder<tyr::planning::State<Kind>, tyr::planning::StateRepository<Kind>>>> {};
        auto owned = pool.make_unique();
        owned->assign(tyr::tests::built_state(cheap->node()));
        owned->set(urd::index<tyr::planning::State<Kind>> {});
        const auto borrowed = tyr::tests::node_of_state<Kind>(urd::resolve(*owned, *repository), cheap->node().metric());
        EXPECT_EQ(tyr::tests::get_applicable_action_bindings(*generator, borrowed, {}), bindings);
        const auto expect_same_node = [](const auto& actual, const auto& expected)
        {
            EXPECT_EQ(actual.metric(), expected.metric());
            EXPECT_TRUE(
                std::ranges::equal(tyr::tests::built_state(actual).fluent_fact_index_values(), tyr::tests::built_state(expected).fluent_fact_index_values()));
            EXPECT_TRUE(std::ranges::equal(tyr::tests::built_state(actual).template atom_indices<::tyr::formalism::DerivedTag>(),
                                           tyr::tests::built_state(expected).template atom_indices<::tyr::formalism::DerivedTag>()));
            EXPECT_TRUE(std::ranges::equal(tyr::tests::built_state(actual).template fterm_index_values<::tyr::formalism::FluentTag>(),
                                           tyr::tests::built_state(expected).template fterm_index_values<::tyr::formalism::FluentTag>()));
        };
        auto unregistered = tyr::tests::Unregistered<Kind> { repository.get() };
        const auto successor = tyr::tests::get_successor_node(*generator, borrowed, *raise, unregistered, *axioms, *monitors);
        static_assert(std::same_as<decltype(successor), const tyr::planning::OwnedNodeBuilderView<Kind>>);
        expect_same_node(successor, raised);
        EXPECT_TRUE(tyr::tests::built_state(successor).pack().index().is_none());
        if constexpr (std::same_as<Kind, GroundTag>)
            expect_same_node(tyr::tests::get_successor_node(*generator, borrowed, *raise, unregistered, *axioms, *monitors), raised);

        auto reference_repository = tyr::planning::StateRepository<Kind>::create(task);
        const auto expected = tyr::tests::get_labeled_successor_nodes(*generator, urd::built_view(cheap->node()), {}, *reference_repository, *axioms, *monitors);
        const auto labeled = tyr::tests::get_labeled_successor_nodes(*generator, borrowed, {}, unregistered, *axioms, *monitors);
        const auto nodes = tyr::tests::get_successor_nodes(*generator, borrowed, {}, unregistered, *axioms, *monitors);
        static_assert(std::same_as<decltype(labeled), const tyr::tests::OwnedLabeledNodeBuilderViewList<Kind>>);
        static_assert(std::same_as<decltype(nodes), const tyr::tests::OwnedNodeBuilderViewList<Kind>>);
        ASSERT_EQ(labeled.size(), 2);
        ASSERT_EQ(labeled.size(), expected.size());
        ASSERT_EQ(nodes.size(), expected.size());
        EXPECT_NE(&tyr::tests::built_state(labeled[0].node()).numeric_storage().values(),
                  &tyr::tests::built_state(labeled[1].node()).numeric_storage().values());
        for (size_t i = 0; i < expected.size(); ++i)
        {
            EXPECT_TRUE(tyr::tests::same_label(labeled[i].label(), expected[i].label()));
            expect_same_node(labeled[i].node(), expected[i].node());
            expect_same_node(nodes[i], expected[i].node());
        }
        const auto retained = std::ranges::find_if(labeled, [&](const auto& node) { return tyr::tests::label_binding(node.label()) == *raise; });
        ASSERT_NE(retained, labeled.end());
        const auto grandchildren = tyr::tests::get_labeled_successor_nodes(*generator, urd::built_view(retained->node()), {}, unregistered, *axioms, *monitors);
        const auto expected_grandchildren = tyr::tests::get_labeled_successor_nodes(*generator, raised, {}, *reference_repository, *axioms, *monitors);
        ASSERT_EQ(grandchildren.size(), expected_grandchildren.size());
        for (size_t i = 0; i < grandchildren.size(); ++i)
        {
            EXPECT_TRUE(tyr::tests::same_label(grandchildren[i].label(), expected_grandchildren[i].label()));
            expect_same_node(grandchildren[i].node(), expected_grandchildren[i].node());
        }
        for (size_t i = 0; i < expected.size(); ++i)
        {
            expect_same_node(labeled[i].node(), expected[i].node());
            expect_same_node(nodes[i], expected[i].node());
        }

        size_t visited = 0;
        EXPECT_TRUE(tyr::tests::for_each_labeled_successor_node(
            *generator,
            borrowed,
            {},
            unregistered,
            *axioms, *monitors,
            [&](const auto& next)
            {
                static_assert(std::same_as<std::remove_cvref_t<decltype(next)>, tyr::planning::OwnedLabeledNodeBuilderView<Kind>>);
                EXPECT_TRUE(tyr::tests::same_label(next.label(), expected.at(visited).label()));
                expect_same_node(next.node(), expected.at(visited++).node());
                return true;
            }));
        EXPECT_EQ(visited, expected.size());
        visited = 0;
        EXPECT_FALSE(tyr::tests::for_each_successor_node(*generator,
                                                         borrowed,
                                                         {},
                                                         unregistered,
                                                         *axioms, *monitors,
                                                         [&](const auto& next)
                                                         {
                                                             static_assert(
                                                                 std::same_as<std::remove_cvref_t<decltype(next)>, tyr::planning::OwnedNodeBuilderView<Kind>>);
                                                             expect_same_node(next, expected.at(visited++).node());
                                                             return false;
                                                         }));
        EXPECT_EQ(visited, 1);
        EXPECT_EQ(repository->template size<::tyr::planning::State<Kind>>(), 3);

        expect_same_node(borrowed, cheap->node());

        const auto raised_packed = tyr::planning::OwnedNodeRecordView<Kind>(raised.pack(), repository.get());
        EXPECT_EQ(tyr::tests::get_packed_successor_node(*generator, borrowed, *raise, *repository, *axioms, *monitors), raised_packed);
        if constexpr (std::same_as<Kind, GroundTag>)
        {
            EXPECT_EQ(tyr::tests::get_packed_successor_node(*generator, borrowed, *raise, *repository, *axioms, *monitors), raised_packed);
        }
        auto generated_delta = tyr::planning::StateDelta {};
        auto generated_successor = tyr::tests::successor_into<Kind>(*repository, repository->state_builder());
        EXPECT_TRUE(generator->generate_successor(borrowed, *raise, *monitors, generated_successor));
        const auto& generated = generated_successor.state;
        generated_delta = std::move(generated_successor.delta);
        auto expected_delta = tyr::planning::StateDelta {};
        tyr::planning::compute_state_delta(tyr::planning::StateContext { (*borrowed.context().task()), tyr::tests::built_state(borrowed) },
                                           tyr::planning::StateContext { *repository, *generated },
                                           expected_delta);
        EXPECT_EQ(generated_delta, expected_delta);
        axioms->extend(*generated, *repository);
        const auto generated_view = urd::resolve(*generated, *repository);
        EXPECT_TRUE(std::ranges::equal(generated_view.fluent_fact_index_values(), tyr::tests::built_state(raised).fluent_fact_index_values()));
        EXPECT_TRUE(std::ranges::equal(generated_view.template atom_indices<::tyr::formalism::DerivedTag>(),
                                       tyr::tests::built_state(raised).template atom_indices<::tyr::formalism::DerivedTag>()));
        EXPECT_TRUE(std::ranges::equal(generated_view.template fterm_index_values<::tyr::formalism::FluentTag>(),
                                       tyr::tests::built_state(raised).template fterm_index_values<::tyr::formalism::FluentTag>()));
        EXPECT_TRUE(owned->index.is_none());
        EXPECT_EQ(repository->template size<::tyr::planning::State<Kind>>(), 3);
    }
    expect_duplicate(tyr::tests::built_state(raised));

    const auto plan =
        tyr::tests::make_plan<Kind>(initial,
                                    { tyr::tests::labeled_record<Kind>(*repository, *cheap), tyr::tests::labeled_record<Kind>(*repository, *raise, raised) });
    EXPECT_EQ(tyr::tests::built_state(plan.start_node()).pack(), tyr::tests::built_state(initial).pack());
    EXPECT_EQ(plan.start_node().metric(), initial.metric());
    EXPECT_FALSE(plan.empty());
    EXPECT_EQ(plan.length(), 2);
    EXPECT_EQ(plan.cost(), raised.metric());
    EXPECT_EQ(tyr::tests::label_binding(plan.labeled_succ_nodes()[0].label()), tyr::tests::label_binding(cheap->label()));
    EXPECT_EQ(tyr::tests::built_state(plan.labeled_succ_nodes()[0].node()).pack(), tyr::tests::built_state(cheap->node()).pack());
    EXPECT_EQ(tyr::tests::label_binding(plan.labeled_succ_nodes()[1].label()), *raise);
    EXPECT_EQ(tyr::tests::built_state(plan.labeled_succ_nodes()[1].node()).pack(), tyr::tests::built_state(raised).pack());
    EXPECT_EQ(plan.goal_node(), static_cast<const tyr::planning::NodeBuilderView<Kind>&>(raised));  // read as the borrowed view
    // Its record, its nodes built and not interned, names none of them; stored (urd's generic insert: its nodes and labeled
    // nodes first), it holds their keys, read through the same repository.
    EXPECT_TRUE(plan.pack().start_node.is_none());
    const auto packed_plan = repository->insert(plan, repository->builders()).first;
    static_assert(std::same_as<std::remove_cvref_t<decltype(packed_plan)>, tyr::planning::PlanView<tyr::DeterministicTag, Kind>>);
    EXPECT_EQ(packed_plan.length(), 2);
    EXPECT_EQ(packed_plan.cost(), raised.metric());
    EXPECT_EQ(packed_plan.start_node().state(), tyr::tests::built_state(initial).pack());
    EXPECT_EQ(tyr::tests::label_binding(packed_plan.labeled_succ_nodes()[1].label()), *raise);
    EXPECT_EQ(packed_plan.goal_node().state(), tyr::tests::built_state(raised).pack());
    const auto empty_plan = tyr::tests::make_plan<Kind>(raised, {});
    EXPECT_TRUE(empty_plan.empty());
    EXPECT_EQ(empty_plan.length(), 0);
    EXPECT_EQ(empty_plan.cost(), 0);
    EXPECT_EQ(tyr::tests::built_state(empty_plan.start_node()).pack(), tyr::tests::built_state(raised).pack());
    EXPECT_EQ(empty_plan.goal_node().metric(), raised.metric());

    const auto disabled = tyr::tests::get_successor_node(*generator, raised, *disable, *repository, *axioms, *monitors);
    EXPECT_NE(tyr::tests::built_state(disabled), tyr::tests::built_state(raised));
    EXPECT_NE(tyr::tests::built_state(disabled), tyr::tests::built_state(initial));
    EXPECT_TRUE(derived_names(tyr::tests::built_state(disabled)).empty());
    EXPECT_EQ(repository->template size<::tyr::planning::State<Kind>>(), 4);
    expect_duplicate(tyr::tests::built_state(disabled));
    expect_duplicate(tyr::tests::built_state(cheap->node()));
    EXPECT_EQ(repository->template size<::tyr::planning::State<Kind>>(), 4);
}

/// Checks the deltas of all successors within the first layers of a breadth-first search from the initial state.
template<TaskKind Kind>
void expect_exact_successor_deltas(const tyr::planning::TaskPtr<Kind>& task, bool concurrent)
{
    SCOPED_TRACE(concurrent ? "concurrent storage" : "sequential storage");
    const auto context = ygg::ExecutionContext::create(1);
    auto axioms = tyr::planning::AxiomEvaluator<Kind>::create(task, context);
    auto monitors = tyr::planning::MonitorProgram<Kind>::create(task, context);
    auto generator = tyr::planning::SuccessorGenerator<Kind>::create(task, context);
    auto repository = tyr::planning::StateRepository<Kind>::create(task, concurrent);

    auto layer = urd::Store<urd::sequence<tyr::planning::OwnedNodeBuilderView<Kind>>> {};
    layer.push_back(tyr::tests::owned_initial_node(*repository, *axioms));
    for (int depth = 0; depth < 3; ++depth)
    {
        auto next = urd::Store<urd::sequence<tyr::planning::OwnedNodeBuilderView<Kind>>> {};
        for (const auto& node : layer)
        {
            expect_generated_successor_deltas(*generator, *repository, *axioms, *monitors, node);
            for (auto& successor : tyr::tests::get_successor_nodes(*generator, node, {}, *repository, *axioms, *monitors))
                next.push_back(std::move(successor));
        }
        layer = std::move(next);
    }
}

}

namespace
{
/// A lifted task of the state tests' fixtures (tests/support/data/planning/state).
tyr::planning::TaskPtr<LiftedTag> make_state_task(const std::string& domain, const std::string& problem)
{
    const auto fixture_root = std::filesystem::path(ROOT_DIR) / "tests/support/data/planning/state";
    return tyr::planning::Task<LiftedTag>::create(make_test_parser(fixture_root / domain).parse_task(fixture_root / problem));
}

/// A small lifted task with derived predicates, numeric fluents and action costs.
tyr::planning::TaskPtr<LiftedTag> make_state_closure_task() { return make_state_task("state_closure_domain.pddl", "state_closure_problem.pddl"); }
}  // namespace

TEST(TyrPlanningStateTest, BuilderIdentityUsesOnlyFluentFactsAndNumericValues)
{
    expect_state_builder_identity<GroundTag>();
    expect_state_builder_identity<LiftedTag>();
}

TEST(TyrPlanningStateTest, BuilderPartsRetainIndependentDataAndRegistration)
{
    const auto lifted_task = make_state_closure_task();
    const auto ground_task = lifted_task->instantiate_ground_task(*ygg::ExecutionContext::create(1)).task;
    ASSERT_TRUE(ground_task);
    expect_state_builder_lifecycle<GroundTag>(ground_task);
    expect_state_builder_lifecycle<LiftedTag>(lifted_task);
}

TEST(TyrPlanningStateTest, GroundBuilderRetainsNonbinaryFactsAndDerivedAtoms)
{
    auto builder = urd::builder<tyr::planning::State<GroundTag>, tyr::planning::StateRepository<GroundTag>> {};
    const auto variable = urd::index<tyr::formalism::FDRVariable<formalism::FluentTag>>(1);
    const auto derived = urd::index<tyr::formalism::Atom<GroundTag, formalism::DerivedTag>>(64);
    builder.resize_fluent_facts(2);
    EXPECT_EQ(tyr::formalism::FDRValue(builder.fact_storage.values[static_cast<ygg::uint_t>(variable.value)]), tyr::formalism::FDRValue::none());
    EXPECT_FALSE(builder.atom_storage.indices.contains(static_cast<ygg::uint_t>(derived.value)));
    builder.set(urd::data<tyr::formalism::FDRFact<formalism::FluentTag>>(variable, tyr::formalism::FDRValue(37)));
    builder.set(derived);
    EXPECT_EQ(tyr::formalism::FDRValue(builder.fact_storage.values[static_cast<ygg::uint_t>(variable.value)]), tyr::formalism::FDRValue(37));
    EXPECT_TRUE(builder.atom_storage.indices.contains(static_cast<ygg::uint_t>(derived.value)));
    EXPECT_FALSE(
        builder.atom_storage.indices.contains(static_cast<ygg::uint_t>((urd::index<tyr::formalism::Atom<GroundTag, formalism::DerivedTag>>(129)).value)));
    EXPECT_EQ(builder.atom_storage.indices.size(), 1);
}

TEST(TyrPlanningStateTest, LiftedBuilderGrowsBinaryStorageAndTrimsClearedFacts)
{
    using Fact = urd::data<tyr::formalism::FDRFact<formalism::FluentTag>>;
    auto builder = urd::builder<tyr::planning::State<LiftedTag>, tyr::planning::StateRepository<LiftedTag>> {};
    const auto low = urd::index<tyr::formalism::FDRVariable<formalism::FluentTag>>(1);
    const auto high = urd::index<tyr::formalism::FDRVariable<formalism::FluentTag>>(130);
    const auto derived = urd::index<tyr::formalism::Atom<GroundTag, formalism::DerivedTag>>(130);
    EXPECT_EQ(tyr::formalism::FDRValue(builder.fact_storage.indices.contains(static_cast<ygg::uint_t>(high.value))), tyr::formalism::FDRValue::none());
    EXPECT_FALSE(builder.atom_storage.indices.contains(static_cast<ygg::uint_t>(derived.value)));
    builder.set(Fact(high, tyr::formalism::FDRValue::none()));
    EXPECT_TRUE(builder.fact_storage.indices.empty());
    builder.set(Fact(low, tyr::formalism::FDRValue(1)));
    builder.set(Fact(high, tyr::formalism::FDRValue(1)));
    builder.set(derived);
    EXPECT_EQ(tyr::formalism::FDRValue(builder.fact_storage.indices.contains(static_cast<ygg::uint_t>(high.value))), tyr::formalism::FDRValue(1));
    EXPECT_TRUE(builder.atom_storage.indices.contains(static_cast<ygg::uint_t>(derived.value)));
    EXPECT_FALSE(
        builder.atom_storage.indices.contains(static_cast<ygg::uint_t>((urd::index<tyr::formalism::Atom<GroundTag, formalism::DerivedTag>>(131)).value)));
    builder.set(Fact(high, tyr::formalism::FDRValue::none()));
    EXPECT_EQ(tyr::formalism::FDRValue(builder.fact_storage.indices.contains(static_cast<ygg::uint_t>(high.value))), tyr::formalism::FDRValue::none());
    EXPECT_EQ(tyr::formalism::FDRValue(builder.fact_storage.indices.contains(static_cast<ygg::uint_t>(low.value))), tyr::formalism::FDRValue(1));
    EXPECT_EQ(builder.fact_storage.indices.size(), 1);
    builder.set(Fact(low, tyr::formalism::FDRValue::none()));
    EXPECT_TRUE(builder.fact_storage.indices.empty());
    EXPECT_TRUE(builder.atom_storage.indices.contains(static_cast<ygg::uint_t>(derived.value)));
}

TEST(TyrPlanningStateTest, DuplicateStatesRetainClosuresAndIndependentTransitionCosts)
{
    expect_packed_state_identity<LiftedTag>();
    expect_packed_state_identity<GroundTag>();
    const auto lifted_task = make_state_closure_task();
    const auto ground_task = lifted_task->instantiate_ground_task(*ygg::ExecutionContext::create(1)).task;
    ASSERT_TRUE(ground_task);
    for (const auto concurrent : { false, true })
    {
        expect_registered_closures_and_transition_costs(lifted_task, concurrent);
        expect_registered_closures_and_transition_costs(ground_task, concurrent);
    }
}

/// Effects that leave a variable unchanged must not appear in a successor's delta: adding a true atom, deleting and re-adding
/// the same atom (move ?from ?to with ?from = ?to), and writing a numeric value without changing it.
TEST(TyrPlanningStateTest, GeneratedSuccessorDeltasAreExact)
{
    const auto lifted_task = make_state_task("state_delta_domain.pddl", "state_delta_problem.pddl");
    const auto ground_task = lifted_task->instantiate_ground_task(*ygg::ExecutionContext::create(1)).task;
    ASSERT_TRUE(ground_task);
    for (const auto concurrent : { false, true })
    {
        expect_exact_successor_deltas(lifted_task, concurrent);
        expect_exact_successor_deltas(ground_task, concurrent);
    }
}
}
