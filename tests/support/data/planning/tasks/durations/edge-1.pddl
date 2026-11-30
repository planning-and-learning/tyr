(define (problem durations_edge-1) (:domain durations_edge)
  (:init (idle) (= (level) 0)) (:goal (used)) (:metric minimize (total-time)))
