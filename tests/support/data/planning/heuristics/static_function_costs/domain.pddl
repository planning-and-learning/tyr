(define (domain static-function-costs)
  (:requirements :strips :typing :action-costs)
  (:types place)
  (:predicates
    (at ?p - place)
    (road ?from ?to - place)
  )
  (:functions
    (total-cost) - number
    (distance ?from ?to - place) - number
    (fee) - number
  )

  (:action drive
    :parameters (?from ?to - place)
    :precondition (and (at ?from) (road ?from ?to))
    :effect (and
      (not (at ?from))
      (at ?to)
      (increase (total-cost) (distance ?from ?to))
    )
  )

  (:action fly
    :parameters (?from ?to - place)
    :precondition (at ?from)
    :effect (and
      (not (at ?from))
      (at ?to)
      (increase (total-cost) (fee))
    )
  )
)
