(define (domain maximize) (:requirements :strips :numeric-fluents)
  (:predicates (open) (done))
  (:functions (score))
  (:action gain :parameters () :precondition (open) :effect (and (not (open)) (done) (increase (score) 3))))
