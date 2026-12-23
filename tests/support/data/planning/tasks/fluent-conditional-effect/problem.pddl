(define (problem fluent-conditional-effect-problem)
  (:domain fluent-conditional-effect)
  (:objects a b c - item)
  (:init
    (unlinked a b)
    (linked c c))
  (:goal (marked b))
)
