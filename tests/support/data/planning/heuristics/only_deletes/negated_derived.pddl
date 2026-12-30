(define (problem negated-derived)
  (:domain only-deletes)
  (:init (alarm) (locked) (sealed))
  (:goal (not (sealed))))
