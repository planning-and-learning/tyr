(define (domain timed-mutex)
  (:requirements :typing :durative-actions :timed-initial-literals)
  (:types agent place)
  (:predicates (at ?x - agent ?p - place) (next ?from ?to - place))
  (:durative-action move
    :parameters (?x - agent ?from ?to - place)
    :duration (= ?duration 1)
    :condition (and (at start (at ?x ?from)) (over all (next ?from ?to)))
    :effect (and (at start (not (at ?x ?from))) (at end (at ?x ?to)))))
