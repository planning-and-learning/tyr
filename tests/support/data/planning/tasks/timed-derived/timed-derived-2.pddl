; The power fails at 1 and is back at 2.
(define (problem timed-derived-2) (:domain timed-derived)
  (:init (power) (at 1 (not (power))) (at 2 (power)))
  (:goal (and (derived-seen) (plain-seen)))
  (:metric minimize (total-time)))
