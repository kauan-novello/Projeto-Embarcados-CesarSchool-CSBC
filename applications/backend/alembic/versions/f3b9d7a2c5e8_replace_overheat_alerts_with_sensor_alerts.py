from typing import Sequence, Union

from alembic import op
import sqlalchemy as sa


revision: str = 'f3b9d7a2c5e8'
down_revision: Union[str, Sequence[str], None] = 'e6c3a8d1f4b7'
branch_labels: Union[str, Sequence[str], None] = None
depends_on: Union[str, Sequence[str], None] = None


def upgrade() -> None:
    op.create_table(
        'sensor_alerts',
        sa.Column('id', sa.UUID(), nullable=False),
        sa.Column('system_id', sa.UUID(), nullable=False),
        sa.Column('metric', sa.String(length=32), nullable=False),
        sa.Column('value', sa.Float(), nullable=False),
        sa.Column('peak_value', sa.Float(), nullable=False),
        sa.Column('threshold', sa.Float(), nullable=False),
        sa.Column('started_at', sa.DateTime(timezone=True), nullable=False),
        sa.Column('resolved_at', sa.DateTime(timezone=True), nullable=True),
        sa.Column('email_to', sa.String(), nullable=True),
        sa.Column('notified', sa.Boolean(), nullable=False, server_default=sa.false()),
        sa.ForeignKeyConstraint(['system_id'], ['pv_systems.id'], ondelete='CASCADE'),
        sa.PrimaryKeyConstraint('id'),
    )
    op.create_index(
        'ix_sensor_alerts_system_id_metric_started_at', 'sensor_alerts', ['system_id', 'metric', 'started_at']
    )
    op.execute(
        """
        INSERT INTO sensor_alerts
            (id, system_id, metric, value, peak_value, threshold, started_at, resolved_at, email_to, notified)
        SELECT id, system_id, 'panel_temp_c', panel_temp_c, panel_temp_c, threshold_c, triggered_at, triggered_at,
               email_to, email_to IS NOT NULL
        FROM overheat_alerts
        """
    )
    op.drop_table('overheat_alerts')


def downgrade() -> None:
    op.create_table(
        'overheat_alerts',
        sa.Column('id', sa.UUID(), nullable=False),
        sa.Column('system_id', sa.UUID(), nullable=False),
        sa.Column('panel_temp_c', sa.Float(), nullable=False),
        sa.Column('threshold_c', sa.Float(), nullable=False),
        sa.Column('email_to', sa.String(), nullable=True),
        sa.Column('triggered_at', sa.DateTime(timezone=True), server_default=sa.text('now()'), nullable=True),
        sa.ForeignKeyConstraint(['system_id'], ['pv_systems.id'], ondelete='CASCADE'),
        sa.PrimaryKeyConstraint('id'),
    )
    op.execute(
        """
        INSERT INTO overheat_alerts (id, system_id, panel_temp_c, threshold_c, email_to, triggered_at)
        SELECT id, system_id, peak_value, threshold, email_to, started_at
        FROM sensor_alerts WHERE metric = 'panel_temp_c'
        """
    )
    op.drop_index('ix_sensor_alerts_system_id_metric_started_at', table_name='sensor_alerts')
    op.drop_table('sensor_alerts')
