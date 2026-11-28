(define (domain strict_duration_greater) (:requirements :strips :durative-actions :duration-inequalities)
  (:predicates (done))
  (:durative-action go :parameters () :duration (> ?duration 5)
    :condition () :effect (at end (done))))
