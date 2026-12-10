# Validation 0.27.0-alpha

Comparer au 0.26, avec bAdaptiveDeaths=1 et modes natifs experimentaux a 0.

- Essayer a 30, 60 et 120 FPS : les gestes et pas doivent rester comparables. L'integration implicite modifie la reponse effective des gains PD, sans promettre une parfaite invariance de framerate dans Havok.
- Comparer les tremblements des articulations avec les reglages MCM par defaut et avec des gains plus eleves. Verifier que le maintien debout et les gestes ne deviennent pas excessivement faibles.
- Attaquant devant, lateralement, derriere et en hauteur : le regard reste borne par rapport au tronc. La tete peut ceder au cou sans doubler la rotation demandee.
- Chute, blessure de la tete, squelette avec ou sans cou dynamique : verifier la flexion protectrice, le relachement et l'absence de torsion forcee.
- Plusieurs PNJ actifs : relever bPerformanceLog=1 avant/apres. Le calcul de signature et d'inertie fait moins de lectures repetees, mais le gain CPU reel n'est pas mesure ici.

Tests numeriques isoles et mannequin, pas de test dans FalloutNV.exe. Aucun nouvel offset/hook natif.
