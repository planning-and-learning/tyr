(define (domain strict_duration_not_equal) (:requirements :strips :durative-actions :duration-inequalities)
  (:predicates (idle) (done))
  (:durative-action go :parameters () :duration (and (>= ?duration 3) (<= ?duration 4) (!= ?duration 3))
    :condition (at start (idle)) :effect (and (at start (not (idle))) (at end (done)))))
