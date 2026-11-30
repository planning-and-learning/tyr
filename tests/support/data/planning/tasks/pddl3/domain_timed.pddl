; Timed operators of PDDL 3 in a temporal domain: the deadline (within), a window (hold-during), what holds after a time
; (hold-after) and a reaction time (always-within), read from the temporal network. One action runs at a time.
(define (domain timed)
  (:requirements :strips :negative-preconditions :durative-actions :constraints)
  (:predicates (a) (b) (lit) (reported) (busy))
  (:durative-action make-a
    :parameters ()
    :duration (= ?duration 2)
    :condition (and (at start (not (a))) (at start (not (busy))))
    :effect (and (at start (busy)) (at end (a)) (at end (not (busy)))))
  (:durative-action make-b
    :parameters ()
    :duration (= ?duration 3)
    :condition (and (at start (a)) (at start (not (b))) (at start (not (busy))))
    :effect (and (at start (busy)) (at end (b)) (at end (not (busy)))))
  (:durative-action report
    :parameters ()
    :duration (= ?duration 1)
    :condition (and (at start (b)) (at start (not (reported))) (at start (not (busy))))
    :effect (and (at start (busy)) (at end (reported)) (at end (not (busy)))))
)
