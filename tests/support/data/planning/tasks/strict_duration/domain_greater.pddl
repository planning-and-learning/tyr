(define (domain strict_duration_greater) (:requirements :strips :durative-actions :duration-inequalities)
  (:predicates (idle) (done))
  (:durative-action go :parameters () :duration (> ?duration 5)
    :condition (at start (idle)) :effect (and (at start (not (idle))) (at end (done)))))
