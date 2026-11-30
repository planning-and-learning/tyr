(define (problem durations_edge_fixed-1) (:domain durations_edge_fixed)
  (:init (idle) (= (level) 0)) (:goal (used)) (:metric minimize (total-time)))
