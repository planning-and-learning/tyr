(define (problem durations_symbolic_cost-1) (:domain durations_symbolic_cost)
  (:init (idle) (= (total-cost) 0)) (:goal (done)) (:metric minimize (total-cost)))
