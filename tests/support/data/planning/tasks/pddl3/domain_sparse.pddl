; A universal constraint over many objects: each ball must be inspected before it is held. Only the bindings a state
; touches leave their monitor's initial formula.
(define (domain sparse)
  (:requirements :strips :typing :constraints)
  (:types ball)
  (:predicates (held ?b - ball) (inspected ?b - ball) (free))
  (:action inspect
    :parameters (?b - ball)
    :precondition (and (not (inspected ?b)))
    :effect (inspected ?b))
  (:action pick
    :parameters (?b - ball)
    :precondition (and (free))
    :effect (and (held ?b) (not (free))))
  (:constraints (forall (?b - ball) (sometime-before (held ?b) (inspected ?b))))
)
