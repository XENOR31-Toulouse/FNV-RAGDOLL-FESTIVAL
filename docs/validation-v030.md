# Validation 0.30.0-alpha

Comparer au 0.29 avec bAdaptiveDeaths=1 et modes natifs experimentaux a 0.

- Feu et electricite : comparer la reaction de mort a 30/60/120 FPS ; verifier les oscillations, le relachement, et les effets des reglages fShake, fLegKick et fFlailTimer. Le modele temporel change la reponse effective. La contraction electrique ne simule pas la physiologie et les tests isoles ne garantissent pas la trajectoire dans Havok.
- Simuler un blocage de plus de 75 ms (50 ms en mode PSI) : les muscles ne doivent pas rattraper les impulsions manquantes ni reutiliser les ancres et observations anciennes. Entre 50 et 75 ms en mode normal, les forces restent plafonnees mais les mesures emploient l'intervalle reel. En dessous d'environ 14 FPS (20 FPS en mode PSI), le garde-fou peut suspendre frequemment les muscles ; mesurer en jeu avant de modifier ce seuil.
- Activer bHavokClock separement : verifier les compteurs avance/attente/recalage dans bPerformanceLog=1, notamment dans VATS, en pause, sur changement de cellule et lors de ralentissements. Les durees restent sur l'horloge de reaction, pas sur PSI. Aucun hook de sous-pas.
- TerrainAware + BraceEnvironment : 8 predictions au maximum par image (16 rayons de prediction). Les confirmations d'appui, la saisie et la recherche d'atterrissage ne sont pas budgetees par ce plafond. Verifier 8 puis 24 acteurs ; l'ordre de parcours tourne pour limiter la famine des predictions.
- LivingReactions optionnel : comparer les secousses electriques et verifier qu'aucun parent anime n'est modifie. Les reactions vivantes restent desactivees par defaut.

Tests numeriques isoles, aucun essai dans FalloutNV.exe ni mesure de gain CPU reel. Aucun nouvel offset/hook natif.
