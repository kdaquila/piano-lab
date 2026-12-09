import jax

# The tests check physics to many digits, so they run JAX in 64-bit. The solver's own
# precision is chosen per run (solid/reference_geometry.py takes a dtype).
jax.config.update("jax_enable_x64", True)
