(define (domain state-metric)
  (:requirements :strips :typing :numeric-fluents)
  (:types item)
  (:predicates (done ?x - item))
  (:functions (fuel-used) - number)
  (:action do
    :parameters (?x - item)
    :precondition (and)
    :effect (and (done ?x) (increase (fuel-used) 5))))
