;; All actions need some q. first and second have the same relaxed rule without it, but with their parameters swapped.
(define (domain shared-projections)
  (:requirements :strips)
  (:predicates (p ?x) (q ?x) (r ?x) (s ?x))
  (:action first
    :parameters (?x ?y)
    :precondition (and (p ?x) (q ?y))
    :effect (and (r ?x) (not (q ?y))))
  (:action second
    :parameters (?y ?x)
    :precondition (and (p ?x) (q ?y))
    :effect (and (r ?x) (not (p ?x))))
  (:action third
    :parameters (?u ?v)
    :precondition (and (p ?u) (q ?v))
    :effect (and (s ?u))))
