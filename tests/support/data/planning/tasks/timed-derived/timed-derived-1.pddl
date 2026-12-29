(define (problem timed-derived-1) (:domain timed-derived)
  (:init (power))
  (:goal (and (derived-seen) (plain-seen)))
  (:metric minimize (total-time)))
