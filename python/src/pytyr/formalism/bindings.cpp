// Copyright (C) 2026 Dominik Drexler
// SPDX-License-Identifier: AGPL-3.0-only

#include "bindings.hpp"

#include "pytyr/module.hpp"

#include <tyr/formalism/enums.hpp>

namespace tyr::formalism
{

void bind_formalism(nb::module_& m)
{
    nb::enum_<BooleanOperatorKind>(m, "BooleanOperatorKind")
        .value("Eq", BooleanOperatorKind::Eq)
        .value("Ne", BooleanOperatorKind::Ne)
        .value("Le", BooleanOperatorKind::Le)
        .value("Lt", BooleanOperatorKind::Lt)
        .value("Ge", BooleanOperatorKind::Ge)
        .value("Gt", BooleanOperatorKind::Gt);

    nb::enum_<ArithmeticOperatorKind>(m, "ArithmeticOperatorKind")
        .value("Add", ArithmeticOperatorKind::Add)
        .value("Sub", ArithmeticOperatorKind::Sub)
        .value("Mul", ArithmeticOperatorKind::Mul)
        .value("Div", ArithmeticOperatorKind::Div);

    nb::enum_<NumericEffectOperatorKind>(m, "NumericEffectOperatorKind")
        .value("Assign", NumericEffectOperatorKind::Assign)
        .value("Increase", NumericEffectOperatorKind::Increase)
        .value("Decrease", NumericEffectOperatorKind::Decrease)
        .value("ScaleUp", NumericEffectOperatorKind::ScaleUp)
        .value("ScaleDown", NumericEffectOperatorKind::ScaleDown);

    bind_parameter(m);
    bind_bound(m);
    bind_duration(m);
    bind_relational(m);
}

}  // namespace tyr::formalism
