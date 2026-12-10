(define (problem durations_decreasing-1) (:domain durations_decreasing)
  (:init (here) (= (total-cost) 0)) (:goal (there)) (:metric minimize (- (total-time) (total-cost))))
