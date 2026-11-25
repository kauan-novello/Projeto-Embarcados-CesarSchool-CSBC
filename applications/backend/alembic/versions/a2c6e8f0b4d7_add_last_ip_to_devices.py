from typing import Sequence, Union

from alembic import op
import sqlalchemy as sa


revision: str = 'a2c6e8f0b4d7'
down_revision: Union[str, Sequence[str], None] = 'f3b9d7a2c5e8'
branch_labels: Union[str, Sequence[str], None] = None
depends_on: Union[str, Sequence[str], None] = None


def upgrade() -> None:
    op.add_column('devices', sa.Column('last_ip', sa.String(length=45), nullable=True))


def downgrade() -> None:
    op.drop_column('devices', 'last_ip')
