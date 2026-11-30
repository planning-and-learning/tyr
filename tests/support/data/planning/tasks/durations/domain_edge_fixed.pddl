(define (domain durations_edge_fixed) (:requirements :strips :durative-actions :duration-inequalities :numeric-fluents)
  (:predicates (idle) (charged) (used))
  (:functions (level))
  ; The square of a duration of 3, a number, reaches the level use needs only within tyr's tolerance (9 against
  ; 9.0000000000001): the solver compares as tyr does, so the task is solvable.
  (:durative-action charge :parameters () :duration (= ?duration 3)
    :condition (at start (idle))
    :effect (and (at start (not (idle))) (at end (charged)) (at end (increase (level) (* ?duration ?duration)))))
  (:durative-action use :parameters () :duration (= ?duration 1)
    :condition (and (at start (charged)) (at start (>= (level) 9.0000000000001)))
    :effect (and (at start (not (charged))) (at end (used)))))
