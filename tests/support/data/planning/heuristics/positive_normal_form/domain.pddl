(define (domain doors)
  (:requirements :strips :typing :negative-preconditions :existential-preconditions :derived-predicates)
  (:types door place)
  (:predicates
    (locked ?d - door)
    (inside ?d - door)
    (left)
    (link ?x ?y - place)
    (secured)
    (connected ?x ?y - place)
  )

  (:derived (secured) (exists (?d - door) (locked ?d)))
  (:derived (connected ?x ?y - place) (link ?x ?y))
  (:derived (connected ?x ?y - place) (exists (?z - place) (and (link ?x ?z) (connected ?z ?y))))

  (:action unlock
    :parameters (?d - door)
    :precondition (locked ?d)
    :effect (not (locked ?d))
  )

  (:action enter
    :parameters (?d - door)
    :precondition (not (locked ?d))
    :effect (inside ?d)
  )

  (:action leave
    :parameters ()
    :precondition (not (secured))
    :effect (left)
  )

  (:action cut
    :parameters (?x ?y - place)
    :precondition (link ?x ?y)
    :effect (not (link ?x ?y))
  )
)
