# Validation 0.23.0-alpha

Reprendre validation-v022.md. Utiliser bAdaptiveDeaths=1 (par defaut), puis comparer au 0.22 dans le meme lieu.

- Debout, pousser dans les quatre directions et en diagonale. Comparer les pas lateraux et eventuels pas croises, particulierement les collisions entre les pieds. Le chemin courbe n'est pas un balayage de collision.
- Blessure d'une jambe : l'autre doit porter davantage. Si elle ne peut pas porter ou le membre de balancement ne peut plus avancer, le controleur doit laisser la chute se produire.
- Observer la fatigue lors de plusieurs pas et mouvements rapides : elle reduit progressivement l'autorite locale, sans augmenter la duree des reactions.
- Tester plusieurs tailles de squelettes et vitesses de simulation ; verifier que la conservation globale de la 0.22 reste active et que le corps ne gagne pas d'elan artificiel.
- Tester TerrainAware separement : les arcs croises ne sont pas utilises dans ce mode car ses rayons ne valident pas une courbe.

Aucun nouvel offset/hook natif. Les appuis et les longueurs du mannequin sont approximatifs ; aucun test dans FalloutNV.exe n'a ete effectue.
