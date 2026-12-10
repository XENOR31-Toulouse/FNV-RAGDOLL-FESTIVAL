# Validation 0.28.0-alpha

Comparer au 0.27 avec bAdaptiveDeaths=1 et modes natifs experimentaux a 0.

- Combat avec de nombreux PNJ : verifier les morts simultanees et la file de poussees differees. Les morts confirmees sont prioritaires, sans couper les morts en cours. Au plafond, le ragdoll natif reste le secours. Le plafond de 8 (modifiable) ne change pas.
- Activer TerrainAware separement : plateformes horizontales et verticales, support tournant, perte d'appui et changement d'objet. Le corps doit reagir relativement a la vitesse du support, et un pas sur le meme support suit les ancres locales. Le contact est revalide a chaque image ; les deplacements brusques annulent le pas.
- TerrainAware + BraceEnvironment + GripEnvironment : saisir un objet dynamique, fixe ou anime ; verifier les relachements, la portee et la reaction opposee. Une valeur numerique invalide doit faire abandonner la saisie.
- Plusieurs acteurs et objets : comparer bPerformanceLog=1 et surveiller les exceptions. Aucun nouveau budget de temps ni accroissement du plafond.

Les tests comprennent des corps et contacts factices. Les pointeurs, le cycle de vie des objets, la physique native, le cout CPU et les plateformes du jeu restent a valider. Aucun nouvel offset/hook natif.
