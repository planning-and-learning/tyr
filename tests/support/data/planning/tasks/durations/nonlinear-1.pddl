(define (problem durations_nonlinear-1) (:domain durations_nonlinear)
  (:init (idle) (= (level) 0)) (:goal (used)) (:metric minimize (total-time)))
