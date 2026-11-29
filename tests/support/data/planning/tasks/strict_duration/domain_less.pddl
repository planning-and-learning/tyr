(define (domain strict_duration_less) (:requirements :strips :durative-actions :duration-inequalities)
  (:predicates (idle) (done))
  (:durative-action go :parameters () :duration (and (>= ?duration 2) (< ?duration 5))
    :condition (at start (idle)) :effect (and (at start (not (idle))) (at end (done)))))
