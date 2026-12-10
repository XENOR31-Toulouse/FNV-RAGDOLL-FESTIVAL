# Validation 0.21.0-alpha

Reprendre validation-v020.md, bAdaptiveDeaths=1, modes natifs experimentaux a 0.

- Humain debout : comparer les chutes vers l'avant, vers l'arriere et lateralement, a vitesse moderee. Les bras doivent varier avec la posture et proteger le visage ou amortir la chute. Une chute verticale ne doit pas creer une orientation horizontale artificielle.
- Observer les coudes et genoux pendant une chute, avec un squelette standard puis NV Compatibility Skeleton : pas de retournement brutal, d'extension impossible ni de membre verrouille. Le guidage a deux segments est approximatif, pas une IK.
- Chute contre un obstacle puis rebond : le reflexe doit suivre la nouvelle situation sans force supplementaire inventee. Comparer un saut dans le vide, une chute contre un mur et une glissade sur une pente ; l'inference cinematique peut confondre une autre impulsion externe avec un contact du decor.
- Comparer les reactions avec bAdaptiveDeaths=0, aux memes endroits et avec les memes sauvegardes. Verifier que la transition vers les gestes au sol de la 0.20 reste fonctionnelle.
- Verifier en particulier que les bras blesses restent plus faibles, que la main a la blessure peut ceder a la protection de chute, et que les poses cibles restent dans la portee anatomique.

Pas de nouveau hook ou offset natif. La DLL doit etre validee en jeu ; les tests de geometrie et de cinematique ne reproduisent pas les contraintes et collisions Havok.
