# Validation 0.25.0-alpha

Comparer au 0.24 avec bAdaptiveDeaths=1, modes natifs experimentaux a 0.

- Humains : verifier l'absence de regression sur les impacts et les pas.
- Chiens, geckos, insectes et autres creatures : comparer en course, au repos, en chute, sur une pente et sur un rebord. La detection morphologique est heuristique ; certaines especes sans os porteurs reconnus n'auront volontairement pas de maintien debout.
- Verifier l'absence de flottement provoque par l'ancien soutien. En mode adaptatif, le soutien des pattes se fait par impulsions opposees, sans annulation de la gravite. L'observation cinematique peut toutefois confondre un appui et une immobilisation temporaire.
- Activer ensuite bTerrainAware=1 et bContactSupport=1 pour tester les contacts natifs separement. Verifier les escaliers, le vide, les obstacles et les acteurs proches ; une requete de rayon indisponible ne doit pas autoriser un pas.
- Comparer les journaux avec bPerformanceLog=1 ; les couts en jeu de la projection etendue aux creatures ne sont pas encore mesures.

Les tests hors jeu comprennent un quadrupede simplifie et un faux monde de rayons. Ils ne valident pas les colliders, les contacts Havok ni la compatibilite des squelettes du jeu. Aucun nouvel offset/hook natif.
