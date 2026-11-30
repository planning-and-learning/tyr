(define (problem durations_combined-1) (:domain durations_combined)
  (:init (here) (= (total-cost) 0)) (:goal (there)) (:metric minimize (+ (total-cost) (total-time))))
