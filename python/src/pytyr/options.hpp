// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#ifndef TYR_PYTHON_OPTIONS_HPP_
#define TYR_PYTHON_OPTIONS_HPP_

#include "pytyr/module.hpp"

#include <boost/mp11/list.hpp>
#include <cstddef>
#include <nanobind/nanobind.h>
#include <string>
#include <tuple>
#include <urd/elements/concepts.hpp>
#include <utility>

namespace tyr
{

/// How Python gives an option of type M: as an M, unless specialized. `refers`: whether the value refers to what Python
/// passed, which the options then keep alive.
template<typename M>
struct OptionArgument
{
    using type = M;
    static constexpr bool refers = false;

    static void assign(M& option, const M& value) { option = value; }
};

template<typename F>
using OptionArgumentOf = OptionArgument<urd::member_type_t<F::member>>;

/// The options T under `name`, from its fields (urd::Fields): each an attribute and a keyword of the constructor, with the
/// default it has in C++; printed with their values.
template<urd::HasFields T>
nb::class_<T> bind_options(nb::module_& m, const std::string& name)
{
    auto cls = nb::class_<T>(m, name.c_str());
    [&]<typename... Fs, std::size_t... Is>(urd::Fields<Fs...>, std::index_sequence<Is...>)
    {
        const auto init = [](T* self, const typename OptionArgumentOf<Fs>::type&... values)
        {
            auto options = T {};
            (OptionArgumentOf<Fs>::assign(options.*Fs::member, values), ...);
            new (self) T(std::move(options));
        };
        const auto keep = []<typename F, std::size_t I>()
        {
            if constexpr (OptionArgumentOf<F>::refers)
                return std::tuple<nb::keep_alive<1, I + 2>> {};  // after self, counted from one
            else
                return std::tuple<> {};
        };
        const auto defaults = T {};
        const auto argument = [&]<typename F>()
        {
            const auto& value = defaults.*F::member;
            if constexpr (requires { value == nullptr; })
                return nb::arg(F::c_name).none() = value;
            else
                return nb::arg(F::c_name) = value;
        };
        std::apply([&](auto... kept) { cls.def("__init__", init, argument.template operator()<Fs>()..., kept...); },
                   std::tuple_cat(keep.template operator()<Fs, Is>()...));
        const auto bind_option = [&]<typename F>()
        {
            using Argument = OptionArgumentOf<F>;
            if constexpr (Argument::refers)
                cls.def_prop_rw(
                    F::c_name,
                    [](const T& self) { return self.*F::member; },
                    [](T& self, const typename Argument::type& value) { Argument::assign(self.*F::member, value); },
                    nb::for_setter(nb::keep_alive<1, 2>()));
            else
                cls.def_rw(F::c_name, F::member);
        };
        (bind_option.template operator()<Fs>(), ...);
        cls.def("__repr__",
                [](nb::handle self)
                {
                    auto written = nb::list();
                    (written.append(nb::str("{}={!r}").format(Fs::c_name, self.attr(Fs::c_name))), ...);
                    return nb::str("{}({})").format(self.type().attr("__name__"), nb::str(", ").attr("join")(written));
                });
    }(typename T::fields {}, std::make_index_sequence<boost::mp11::mp_size<typename T::fields>::value> {});
    return cls;
}

}  // namespace tyr

#endif
