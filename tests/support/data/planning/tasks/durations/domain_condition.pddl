(define (domain durations_condition) (:requirements :strips :durative-actions :duration-inequalities :numeric-fluents)
  (:predicates (idle) (done))
  (:functions (fuel))
  ; ?duration in a start condition: tyr rejects the task (it reads ?duration only in effects of an action whose start
  ; fixes it).
  (:durative-action drive :parameters () :duration (and (>= ?duration 1) (<= ?duration 10))
    :condition (and (at start (idle)) (at start (>= (fuel) (* ?duration 2))))
    :effect (and (at start (not (idle))) (at end (done)) (at end (decrease (fuel) (* ?duration 2))))))
