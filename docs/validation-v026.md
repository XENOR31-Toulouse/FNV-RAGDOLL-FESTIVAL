# Validation 0.26.0-alpha

- Par defaut (bAdaptiveDeaths=1, options natives experimentales a 0) : verifier les phases au sol, les impacts successifs, les projections et l'absence de regression des forces musculaires. La vitesse observee est memorisee apres les impulsions du plugin.
- Les couples internes ne doivent pas ecrire dans un corps anime. Comparer les reactions explosives et les squelettes partiellement dynamiques.
- Activer TerrainAware puis BraceEnvironment separement : tester chute vers un mur, vers le sol, vers un obstacle hors portee. Le rayon du torse est une prediction courte, pas une preuve de contact ; la main effectue toujours son propre rayon.
- TerrainAware : essayer pentes douces, pentes fortes, escaliers, bord de plateforme. Les quatre echantillons locaux refusent les zones trop inclinees ou inconnues ; ils ne testent pas tout le volume du pied.
- Comparer cout CPU et rayons avec bPerformanceLog=1. Les nouvelles requetes sont bornees mais leur cout reel n'est pas mesure ici.

Tests sur mannequin et faux rayons, aucun nouveau hook ni offset natif. Aucun essai dans le jeu.
