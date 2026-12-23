(define (domain fluent-conditional-effect)
  (:requirements :adl :typing)
  (:types item)
  (:predicates
    (unlinked ?x ?y - item)
    (linked ?x ?y - item)
    (ready ?x - item)
    (marked ?x - item))

  (:action link
    :parameters (?x ?y - item)
    :precondition (unlinked ?x ?y)
    :effect (and
      (not (unlinked ?x ?y))
      (linked ?x ?y)
      (ready ?x)))

  (:action mark-linked
    :parameters (?x - item)
    :precondition (ready ?x)
    :effect (forall (?y - item)
      (when (linked ?x ?y)
        (marked ?y))))
)
