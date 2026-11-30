(define (problem durations_symbolic_metric-2) (:domain durations_symbolic_metric)
  (:init (idle) (= (level) 0) (= (area) 0)) (:goal (done)) (:metric minimize (area)))
