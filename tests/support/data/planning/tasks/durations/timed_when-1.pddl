(define (problem durations_timed_when-1) (:domain durations_timed_when)
  (:init (idle)) (:goal (and (worked) (bonus))) (:metric minimize (total-time)))
