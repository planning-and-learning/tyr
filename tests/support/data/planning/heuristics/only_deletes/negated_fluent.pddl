(define (problem negated-fluent)
  (:domain only-deletes)
  (:init (alarm) (locked) (sealed))
  (:goal (not (locked))))
