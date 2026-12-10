(define (problem durations_squared_cost-1) (:domain durations_squared_cost)
  (:init (here) (= (total-cost) 0)) (:goal (there)) (:metric minimize (* (total-cost) (total-cost))))
