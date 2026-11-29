(define (problem initial-values-1) (:domain initial-values)
  (:init (= (fuel) (* 2 (+ (capacity) 1))) (= (capacity) 4))
  (:goal (done)))
