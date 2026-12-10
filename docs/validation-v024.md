# Validation 0.24.0-alpha

Comparer au 0.23 avec bAdaptiveDeaths=1, options natives experimentales a 0.

- Postures initiales : acteur debout, courant, accroupi, assis, allonge, en saut/chute. Le maintien debout doit etre reserve aux poses compatibles. Les hauteurs des deux jambes et la vitesse verticale constituent une heuristique, non une lecture de l'etat exact d'animation.
- Impacts successifs pendant le maintien, la chute et les gestes au sol : la force locale diminue et la duree ne redemarre pas. Les chocs connus ne doivent pas etre pris pour des rebonds du decor.
- Comparer mort sur impact et mort sans impact connu (script de test) apres un impact non fatal ancien. Un candidat non confirme de plus de 200 ms est ignore, un candidat confirme est conserve pendant l'attente physique. Verifier l'ordre effectif OnHit/OnDeath et l'absence de projection inventee.
- Au sol, comparer sur le dos, sur le ventre et sur le cote. Observer des pauses, des gestes alternes, des mains qui restent dans leur portee et pas de repli cumulatif des jambes. Le plancher geometrique ne prouve pas l'absence de penetration.
- Tester plusieurs tailles de squelettes : la limite de traction suit la longueur anatomique, sans depasser fArmMaxSpeed. Les contacts et articulations Havok ne sont pas simules dans les tests.

Aucun nouvel offset ni hook. Les options MCM natives experimentales restent desactivees. Le code est encore alpha.
