(define (domain durations_timed_when) (:requirements :strips :durative-actions :conditional-effects)
  (:predicates (ready) (idle) (bonus) (worked))
  ; Work gives a bonus at its end where it started ready (a when timed at its start, its effect at its end).
  (:durative-action prepare :parameters () :duration (= ?duration 1)
    :condition (at start (idle))
    :effect (and (at start (not (idle))) (at end (idle)) (at end (ready))))
  (:durative-action work :parameters () :duration (= ?duration 2)
    :condition (at start (idle))
    :effect (and (at start (not (idle))) (at end (worked)) (when (at start (ready)) (at end (bonus))))))
