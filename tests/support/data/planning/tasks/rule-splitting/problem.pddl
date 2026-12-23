;; Two towers, b1 on b2 on b3 and b4 on b5; b3 goes onto b1.
(define (problem rule-splitting)
  (:domain rule-splitting)
  (:objects b1 b2 b3 b4 b5 base)
  (:init (on b1 b2) (on b2 b3) (on b3 base) (on b4 b5) (on b5 base) (clear b1) (clear b4))
  (:goal (and (on b3 b1))))
