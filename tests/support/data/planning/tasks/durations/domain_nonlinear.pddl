(define (domain durations_nonlinear) (:requirements :strips :durative-actions :duration-inequalities :numeric-fluents)
  (:predicates (idle) (charged) (used))
  (:functions (level))
  ; ?duration in an end effect of an action whose duration lies in [1, 4], not fixed at its start: tyr rejects the
  ; task.
  (:durative-action charge :parameters () :duration (and (>= ?duration 1) (<= ?duration 4))
    :condition (at start (idle))
    :effect (and (at start (not (idle))) (at end (charged)) (at end (increase (level) (* ?duration ?duration)))))
  (:durative-action use :parameters () :duration (= ?duration 1)
    :condition (and (at start (charged)) (at start (>= (level) 9)))
    :effect (and (at start (not (charged))) (at end (used)))))
