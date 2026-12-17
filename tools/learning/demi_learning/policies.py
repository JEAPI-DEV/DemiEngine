"""SB3 policy adapter that leaves tensor preprocessing in the authored graph."""

from stable_baselines3.common.policies import MultiInputActorCriticPolicy


class GraphPolicy(MultiInputActorCriticPolicy):
    """Reuse SB3 heads and distributions without its float/one-hot conversion."""

    def extract_features(self, observations, features_extractor=None):
        if not self.share_features_extractor:
            raise ValueError("GraphPolicy requires a shared feature extractor")
        extractor = self.features_extractor if features_extractor is None else features_extractor
        return extractor(observations)

    def get_distribution(self, observations):
        features = self.extract_features(observations, self.pi_features_extractor)
        latent = self.mlp_extractor.forward_actor(features)
        return self._get_action_dist_from_latent(latent)

    def predict_values(self, observations):
        features = self.extract_features(observations, self.vf_features_extractor)
        latent = self.mlp_extractor.forward_critic(features)
        return self.value_net(latent)
