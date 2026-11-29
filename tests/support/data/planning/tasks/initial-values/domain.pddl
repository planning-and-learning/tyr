(define (domain initial-values) (:requirements :strips :numeric-fluents)
  (:predicates (done))
  (:functions (fuel) (capacity))
  (:action burn :parameters () :precondition (>= (fuel) (capacity)) :effect (and (done) (decrease (fuel) 1))))
