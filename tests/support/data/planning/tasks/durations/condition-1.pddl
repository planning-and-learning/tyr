(define (problem durations_condition-1) (:domain durations_condition)
  (:init (idle) (= (fuel) 6)) (:goal (done)) (:metric minimize (total-time)))
