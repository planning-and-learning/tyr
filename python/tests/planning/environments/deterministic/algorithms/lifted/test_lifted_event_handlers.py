# Copyright (C) 2026 Dominik Drexler
# SPDX-License-Identifier: GPL-3.0-or-later

from python.tests.planning.support.lifted import Node
from typing_extensions import override

from pytyr import planning

Plan = planning.lifted.deterministic.PlanBuilderView


IwStatistics = planning.lifted.deterministic.iw.Statistics


SearchStatus = planning.SearchStatus


def test_algorithm_event_handler_subclasses_can_call_super_constructor() -> None:
    class AStarEventHandler(planning.lifted.deterministic.astar_eager.EventHandler):
        def __init__(self) -> None:
            super().__init__()

        @override
        def on_start_search(self, node: Node, f_value: float) -> None:
            pass

        @override
        def on_end_search(self, status: SearchStatus, statistics: planning.Statistics) -> None:
            pass

        @override
        def on_solved(self, plan: Plan) -> None:
            pass

    class BRFSEventHandler(planning.lifted.deterministic.brfs.EventHandler):
        def __init__(self) -> None:
            super().__init__()

        @override
        def on_start_search(self, node: Node) -> None:
            pass

        @override
        def on_finish_layer(self, layer: int, statistics: planning.Statistics) -> None:
            pass

        @override
        def on_end_search(self, status: SearchStatus, statistics: planning.Statistics) -> None:
            pass

        @override
        def on_solved(self, plan: Plan) -> None:
            pass

    class GBFSEventHandler(planning.lifted.deterministic.gbfs_lazy.EventHandler):
        def __init__(self) -> None:
            super().__init__()

        @override
        def on_start_search(self, node: Node, h_value: float) -> None:
            pass

        @override
        def on_new_best_h_value(self, h_value: float) -> None:
            pass

        @override
        def on_end_search(self, status: SearchStatus, statistics: planning.Statistics) -> None:
            pass

        @override
        def on_solved(self, plan: Plan) -> None:
            pass

    class IWEventHandler(planning.lifted.deterministic.iw.EventHandler):
        def __init__(self) -> None:
            super().__init__()
            self.algorithm_statistics = planning.lifted.deterministic.iw.Statistics()

        @override
        def on_start_search(self, max_arity: int) -> None:
            pass

        @override
        def on_start_arity(self, arity: int) -> None:
            pass

        @override
        def on_end_arity(self, arity: int, status: SearchStatus) -> None:
            pass

        @override
        def on_end_search(self, status: SearchStatus, statistics: planning.Statistics) -> None:
            pass

        @override
        def on_solved(self, arity: int) -> None:
            pass

        @override
        def get_statistics(self) -> planning.lifted.deterministic.iw.Statistics:
            return self.algorithm_statistics

    class SIWEventHandler(planning.lifted.deterministic.siw.EventHandler):
        def __init__(self) -> None:
            super().__init__()
            self.algorithm_statistics = planning.lifted.deterministic.siw.Statistics()

        @override
        def on_start_search(self) -> None:
            pass

        @override
        def on_start_subsearch(self, subsearch_index: int) -> None:
            pass

        @override
        def add_subsearch_statistics(
            self, search_statistics: planning.Statistics, solver_statistics: IwStatistics
        ) -> None:
            pass

        @override
        def on_end_subsearch(self, subsearch_index: int, status: SearchStatus) -> None:
            pass

        @override
        def on_end_search(self, status: SearchStatus, statistics: planning.Statistics) -> None:
            pass

        @override
        def on_solved(self, plan: Plan) -> None:
            pass

        @override
        def get_statistics(self) -> planning.lifted.deterministic.siw.Statistics:
            return self.algorithm_statistics

    for event_handler_class, event_handler_base in (
        (AStarEventHandler, planning.lifted.deterministic.astar_eager.EventHandler),
        (BRFSEventHandler, planning.lifted.deterministic.brfs.EventHandler),
        (GBFSEventHandler, planning.lifted.deterministic.gbfs_lazy.EventHandler),
        (IWEventHandler, planning.lifted.deterministic.iw.EventHandler),
        (SIWEventHandler, planning.lifted.deterministic.siw.EventHandler),
    ):
        assert isinstance(event_handler_class(), event_handler_base)
