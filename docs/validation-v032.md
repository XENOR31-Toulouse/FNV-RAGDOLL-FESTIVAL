# Validation 0.32.0-alpha

Comparer au 0.31 avec bAdaptiveDeaths=1, puis bTerrainAware=1 si le mode experimental est valide dans votre installation.

- Pas avant, arriere, lateraux et croises : observer la souplesse du lever et de la pose du pied, la transition vers la jambe porteuse et les pas repetes. Le lissage de la cible ne garantit pas la vitesse reelle d'un corps contraint.
- Coup additionnel sur la jambe porteuse pendant un pas : le geste doit etre abandonne quand l'appui estime ou la capacite musculaire devient insuffisante. Comparer les 30/60/120 FPS ; verifier qu'une observation isolee d'appui perdu ne rend pas les pas trop fragiles.
- Pied en retard, obstacle, chute et escalier : le geste ne doit pas compter le pied mobile comme appui avant l'arrivee estimee ; le delai additionnel est borne a 120 ms, sans prolonger l'agonie. Apres abandon, les appuis sont reevalues normalement a l'image suivante.
- Avec TerrainAware, le contact observe est requis pour terminer le pas, et les ancres mobiles doivent rester valides. Sans ce mode, la pose reste une estimation geometrique et cinematique.
- Verifier le mode historique bAdaptiveDeaths=0 : trajectoire et delai de pas historiques inchanges.

Tests hors moteur : trajectoire et derivees aux extremites, horloge modulo 2^32, delai de pose, proximite et vitesse, et integration du controleur avec mannequin. Pas de collision Havok ni d'essai dans FalloutNV.exe.
