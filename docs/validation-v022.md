# Validation 0.22.0-alpha

Comparer au 0.21 avec bAdaptiveDeaths=1 et modes natifs experimentaux a 0.

- Humain debout, impacts faibles et forts : comparer la hauteur de maintien, les pas et la vitesse de chute. Les corrections de moment sont reparties vers les mollets/pieds d'appui estimes ; un plafond commun peut reduire la force lorsque les appuis sont tres legers.
- Chute libre et projection : la rotation deja acquise doit etre conservee par les actions musculaires internes (le moteur peut naturellement la modifier via les contacts). Aucun freinage global artificiel.
- Chute et passage au sol : verifier que la pose initiale cede progressivement aux gestes protecteurs. Comparer les coudes/genoux et la main a la blessure.
- Essayer a plusieurs framerates, squelettes et nombres de PNJ. Mesurer avec bPerformanceLog=1 ; les calculs supplementaires ne sont pas encore mesures dans le jeu.
- Tester les options de saisie experimentale separement : la projection est omise quand cette saisie est activee, puisqu'un objet externe peut fournir un effort reel.

Les tests hors jeu verifient P/L a positions fixes. Pas de preuve de conservation pendant le solveur natif, pas de nouveau hook, pas de contacts natifs obligatoires. Ne pas publier comme stable avant essais in-game.
