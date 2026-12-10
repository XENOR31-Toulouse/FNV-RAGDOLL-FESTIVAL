# Validation 0.33.0-alpha

Comparer au 0.32 avec bAdaptiveDeaths=1, fArms par defaut et modes natifs experimentaux a 0.

- Agonie debout : comparer un acteur relativement immobile, un impact lateral, une bascule avant/arriere et des pas successifs. Les bras devraient reagir a l'observation de desequilibre, plutot qu'a un moulinet continu.
- Comparer les pas de chaque jambe et des directions opposees. L'alternance doit suivre le geste du pied, puis disparaitre en fin de pas. La cible est lissee dans le repere du tronc ; sa trajectoire n'est pas une animation.
- Tester un bras atteint, la main a la blessure et le passage a la protection pendant la chute. La main a la blessure reste prioritaire et la fatigue reduit l'effort.
- fArms=0 doit supprimer le nouveau geste debout ; la main a la blessure et les reflexes de chute restent independants. Tester bAdaptiveDeaths=0 : ancien moulinet conserve.
- Les mesures sont cinematiques et les appuis par defaut estimes. La projection conservatrice existante reste active ; le nouveau controleur ne calcule pas une annulation exacte du moment du tronc. Verifier les mouvements et les contraintes a 30/60/120 FPS.

Tests isoles de la demande, des cibles, de la symetrie, de l'alternance, du sens de rotation et de la reinitialisation du mannequin. Aucun nouvel offset ou hook ; aucune validation dans FalloutNV.exe.
