;; Actions that only delete: what their negated conditions need, no added atom asks for.
(define (domain only-deletes)
  (:requirements :strips :negative-preconditions :derived-predicates)
  (:predicates (alarm) (guarded) (locked) (sealed))
  (:derived (guarded) (alarm))
  (:action disable
    :parameters ()
    :precondition (and)
    :effect (not (alarm)))
  (:action unlock
    :parameters ()
    :precondition (not (alarm))
    :effect (not (locked)))
  (:action unseal
    :parameters ()
    :precondition (not (guarded))
    :effect (not (sealed))))
