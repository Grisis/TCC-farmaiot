import boto3
import json
from boto3.dynamodb.conditions import Key, Attr
from datetime import datetime, timezone

dynamodb = boto3.resource('dynamodb', region_name='sa-east-1')
table = dynamodb.Table('farmaiot-dados')

def lambda_handler(event, context):
    headers = {
        'Access-Control-Allow-Origin': '*',
        'Access-Control-Allow-Headers': 'authorization, content-type',
        'Access-Control-Allow-Methods': 'GET, OPTIONS'
    }

    # Parâmetros opcionais de período vindos da query string
    params = event.get('queryStringParameters') or {}
    inicio = params.get('inicio')  # ISO8601 ex: 2026-04-20T00:00:00.000Z
    fim    = params.get('fim')     # ISO8601 ex: 2026-04-21T23:59:59.000Z

    try:
        if inicio and fim:
            # Busca por período — sem limite de registros
            response = table.query(
                KeyConditionExpression=
                    Key('device').eq('farmaiot-esp32') &
                    Key('timestamp').between(inicio, fim),
                ScanIndexForward=True  # ordem cronológica
            )
        else:
            # Busca padrão — últimos 100 registros (dashboard)
            response = table.query(
                KeyConditionExpression=Key('device').eq('farmaiot-esp32'),
                ScanIndexForward=False,  # mais recente primeiro
                Limit=100
            )

        items = response.get('Items', [])

        # Paginação automática para períodos longos
        while 'LastEvaluatedKey' in response and inicio and fim:
            response = table.query(
                KeyConditionExpression=
                    Key('device').eq('farmaiot-esp32') &
                    Key('timestamp').between(inicio, fim),
                ScanIndexForward=True,
                ExclusiveStartKey=response['LastEvaluatedKey']
            )
            items.extend(response.get('Items', []))

        return {
            'statusCode': 200,
            'headers': headers,
            'body': json.dumps(items, default=str)
        }

    except Exception as e:
        return {
            'statusCode': 500,
            'headers': headers,
            'body': json.dumps({'error': str(e)})
        }
