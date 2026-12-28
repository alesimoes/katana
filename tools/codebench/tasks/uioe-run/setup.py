import secrets


def setup(work):
    seed = secrets.token_hex(4)
    return dict(vars={"seed": seed}, agent_env={"CHECKS_SEED": seed})
