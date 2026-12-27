; Of the cells visited only those of the goal matter, and the lamp never does.
(define (domain goal-relevance)
  (:requirements :strips :typing :negative-preconditions :conditional-effects :derived-predicates :action-costs)
  (:types cell)
  (:predicates
    (next ?from ?to - cell)
    (at ?c - cell)
    (visited ?c - cell)
    (lit)
    (dusty ?c - cell)
    (explored ?c - cell))
  (:functions (total-cost) - number)

  (:derived (explored ?c - cell) (visited ?c))

  (:action move
    :parameters (?from ?to - cell)
    :precondition (and (at ?from) (next ?from ?to))
    :effect (and (not (at ?from)) (at ?to) (visited ?to) (increase (total-cost) 1)))

  (:action switch-on
    :parameters ()
    :precondition (not (lit))
    :effect (and (lit) (increase (total-cost) 1)))

  ; Its cost is one per dusty cell: the cells it cleans count, though none matters.
  (:action sweep
    :parameters (?c - cell)
    :precondition (at ?c)
    :effect (and (visited ?c) (forall (?d - cell) (when (dusty ?d) (and (not (dusty ?d)) (increase (total-cost) 1)))))))
