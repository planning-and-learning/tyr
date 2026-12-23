;; The effects of move use different variables: none of them needs ?b, ?from and ?to together.
(define (domain rule-splitting)
  (:requirements :strips)
  (:predicates (on ?b ?below) (clear ?b))
  (:action move
    :parameters (?b ?from ?to)
    :precondition (and (clear ?b) (on ?b ?from) (clear ?to))
    :effect (and (on ?b ?to) (clear ?from) (not (on ?b ?from)) (not (clear ?to)))))
