(define (domain durations_condition) (:requirements :strips :durative-actions :duration-inequalities :numeric-fluents)
  (:predicates (idle) (done))
  (:functions (fuel))
  ; Driving burns 2 fuel per time unit: a start condition bounds the duration by the fuel (at most 3 with 6), and the
  ; fuel left is 6 - 2 ?duration, whose duration is not fixed.
  (:durative-action drive :parameters () :duration (and (>= ?duration 1) (<= ?duration 10))
    :condition (and (at start (idle)) (at start (>= (fuel) (* ?duration 2))))
    :effect (and (at start (not (idle))) (at end (done)) (at end (decrease (fuel) (* ?duration 2))))))
