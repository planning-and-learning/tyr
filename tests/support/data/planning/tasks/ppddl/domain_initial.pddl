; A probabilistic initial state (PPDDL): the coin lands heads with probability 0.6, the die shows one of three faces.
(define (domain initial)
  (:requirements :strips :probabilistic-effects)
  (:predicates (heads) (face-one) (face-two) (face-three) (done))
  (:action finish
    :parameters ()
    :precondition (heads)
    :effect (done))
)
